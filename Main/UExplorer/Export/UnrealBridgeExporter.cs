using System.Globalization;
using System.Net.Http;
using System.Numerics;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;
using System.Text.RegularExpressions;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Component.Landscape;
using CUE4Parse.UE4.Assets.Exports.Engine.Font;
using CUE4Parse.UE4.Assets.Exports.Material;
using CUE4Parse.UE4.Assets.Exports.SkeletalMesh;
using CUE4Parse.UE4.Assets.Exports.Sound;
using CUE4Parse.UE4.Assets.Exports.Sound.Node;
using CUE4Parse.UE4.Assets.Exports.StaticMesh;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Assets.Objects.Properties;
using CUE4Parse.UE4.Assets.Exports.Texture;
using CUE4Parse.UE4.Objects.Engine;
using CUE4Parse.UE4.Objects.Engine.Curves;
using CUE4Parse.UE4.Objects.PhysicsEngine;
using CUE4Parse.UE4.Objects.UObject;
using CUE4Parse_Conversion.Dto;
using CUE4Parse_Conversion.Sounds;
using CUE4Parse_Conversion.Textures;
using SixLabors.ImageSharp;
using UExplorer.Rendering;
using UExplorer.Scene;
using UExplorer.UI.Editors;

namespace UExplorer.Export;

/// <summary>
/// Exports Meshes, Materials, Material Instances, Niagara VFX, and Worlds (.umap) into a structured
/// Unreal Engine 5 Bridge package (<c>%LOCALAPPDATA%/UExplorer/UnrealBridge/</c>) and notifies the
/// UE5 <c>UExplorerBridge</c> plugin via local HTTP (<c>http://127.0.0.1:47291/import</c>) and a file queue.
/// </summary>
public static partial class UnrealBridgeExporter
{
    public const int BridgePort = 47291;
    /// <summary>False when running inside the Unreal plugin (UExplorer.Host): exports are imported in-process, no queue / HTTP ping.</summary>
    public static bool QueueForBridge = true;
    private static readonly HttpClient _http = new() { Timeout = TimeSpan.FromMilliseconds(750) };
    private sealed class FiniteFloatConverter : JsonConverter<float>
    {
        public override float Read(ref Utf8JsonReader reader, Type typeToConvert, JsonSerializerOptions options) => reader.GetSingle();
        public override void Write(Utf8JsonWriter writer, float value, JsonSerializerOptions options) => writer.WriteNumberValue(float.IsFinite(value) ? value : 0f);
    }

    private sealed class FiniteDoubleConverter : JsonConverter<double>
    {
        public override double Read(ref Utf8JsonReader reader, Type typeToConvert, JsonSerializerOptions options) => reader.GetDouble();
        public override void Write(Utf8JsonWriter writer, double value, JsonSerializerOptions options) => writer.WriteNumberValue(double.IsFinite(value) ? value : 0d);
    }

    private static readonly JsonSerializerOptions _jsonOpts = new()
    {
        WriteIndented = true,
        Converters = { new FiniteFloatConverter(), new FiniteDoubleConverter() }
    };

    public static string BridgeRootDir =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "UExplorer", "UnrealBridge");

    public static string ExportsDir => Path.Combine(BridgeRootDir, "Exports");
    public static string QueueDir => Path.Combine(BridgeRootDir, "Queue");

    public sealed record ExportOutcome(bool Success, string AssetKind, string AssetName, string OutputDirectory, string ManifestPath, string Message);

    public static ExportOutcome ExportByPackagePath(IFileProvider provider, string packagePath, string? preferredName = null, Action<string>? log = null)
    {
        ArgumentNullException.ThrowIfNull(provider);
        if (string.IsNullOrWhiteSpace(packagePath))
            return new ExportOutcome(false, "Unknown", "", "", "", "Package path is empty.");

        try
        {
            if (!provider.TryLoadPackage(packagePath, out var pkg))
                return new ExportOutcome(false, "Unknown", preferredName ?? packagePath, "", "", $"Could not load package '{packagePath}'.");

            var exports = pkg.GetExports().ToList();
            UObject? primary = null;
            if (!string.IsNullOrWhiteSpace(preferredName))
                primary = exports.FirstOrDefault(e => e.Name.Equals(preferredName, StringComparison.OrdinalIgnoreCase));
            primary ??= exports.FirstOrDefault(e => e is UWorld)
                        ?? exports.FirstOrDefault(e => e is UCurveLinearColorAtlas or UCurveBase)
                        ?? exports.FirstOrDefault(e => e is UStaticMesh or USkeletalMesh or UUnrealMaterial or UTexture or USoundWave or USoundCue or UFont or UFontFace)
                        ?? exports.FirstOrDefault(e => e.ExportType is "BuildingTextureData")
                        ?? exports.FirstOrDefault(e => e.ExportType is "NiagaraSystem")
                        ?? exports.FirstOrDefault(e => e.ExportType is "NiagaraEmitter")
                        ?? exports.FirstOrDefault(e => e.ExportType is "ParticleSystem")
                        ?? exports.FirstOrDefault(e => e.ExportType is "LevelSequence" or "TemplateSequence")
                        ?? exports.FirstOrDefault(e => e.ExportType is "WidgetBlueprintGeneratedClass")
                        ?? exports.FirstOrDefault();

            if (primary is null)
                return new ExportOutcome(false, "Unknown", preferredName ?? packagePath, "", "", $"No exportable objects found in '{packagePath}'.");

            return ExportObject(primary, provider, log);
        }
        catch (Exception ex)
        {
            return new ExportOutcome(false, "Unknown", preferredName ?? packagePath, "", "", $"Export failed: {ex.Message}");
        }
    }

    // ---------------------------------------------------------------- Standalone Blueprint (components only, no Kismet)

    /// <summary>
    /// Export a Blueprint's component tree (meshes, relative transforms) directly from the class
    /// asset, with NO level/World required and NO event-graph/Kismet reconstruction — exactly the
    /// same component-template data the World-export's per-actor Blueprint handling already reads via
    /// BlueprintComponents.Build, just called standalone for a double-clicked Blueprint ghost item.
    /// </summary>
    private static ExportOutcome ExportBlueprint(UBlueprintGeneratedClass bpClass, Action<string>? log)
    {
        var name = bpClass.Name.EndsWith("_C", StringComparison.OrdinalIgnoreCase) ? bpClass.Name[..^2] : bpClass.Name;
        var safeName = SanitizeName(name);
        var outDir = PrepareExportDir("Blueprint", safeName);
        var meshesDir = Path.Combine(outDir, "Meshes");
        var matsDir = Path.Combine(outDir, "Materials");
        Directory.CreateDirectory(meshesDir);
        Directory.CreateDirectory(matsDir);

        var exportedMeshes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var exportedMaterials = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);

        string EnsureMeshExported(UStaticMesh sm)
        {
            var key = sm.GetPathName();
            if (exportedMeshes.TryGetValue(key, out var existing)) return existing;
            var mSafe = SanitizeName(sm.Name);
            var mDir = Path.Combine(meshesDir, mSafe);
            Directory.CreateDirectory(mDir);
            var mJson = WriteStaticMeshFiles(sm, mDir, matsDir, exportedMaterials);
            exportedMeshes[key] = mJson;
            return mJson;
        }

        string EnsureMaterialExported(MaterialAsset matAsset)
        {
            var key = matAsset.CookedMaterial?.GetPathName() ?? matAsset.Name;
            if (exportedMaterials.TryGetValue(key, out var existing)) return existing;
            var (mJson, _) = GetOrExportMaterialFiles(matAsset, matsDir);
            exportedMaterials[key] = mJson;
            return mJson;
        }

        // No level/scene -> roots have Parent == null -> WorldMatrix resolves to pure local space,
        // which is exactly what we want for a standalone (not-yet-placed-in-a-world) Blueprint.
        var roots = BlueprintComponents.Build(bpClass, scene: null, isHlod: false);
        var meshNodes = new List<SceneMesh>();
        void Collect(SceneObject node)
        {
            if (node is SceneMesh sm) meshNodes.Add(sm);
            foreach (var child in node.Children) Collect(child);
        }
        foreach (var root in roots) Collect(root);

        var bpComps = new List<object>(meshNodes.Count);
        foreach (var csm in meshNodes)
        {
            var world = csm.WorldMatrix;
            Vector3 rLoc = Vector3.Zero, rRot = Vector3.Zero, rScl = Vector3.One;
            if (Matrix4x4.Decompose(world, out var rs, out var rq, out var rt))
            {
                rLoc = new Vector3(rt.X, rt.Z, rt.Y) * 100f;
                rScl = new Vector3(rs.X, rs.Z, rs.Y);
                var ur = UnrealSpace.ToUnrealQuat(Quaternion.Normalize(rq)).Rotator();
                rRot = new Vector3(ur.Pitch, ur.Yaw, ur.Roll);
            }
            bpComps.Add(new
            {
                CompName = csm.Name,
                MeshName = csm.Mesh.Name,
                MeshJson = EnsureMeshExported(csm.Mesh),
                Materials = csm.Materials.Select(m => m is not null ? EnsureMaterialExported(m) : null).ToArray(),
                RelLocationCm = new[] { rLoc.X, rLoc.Y, rLoc.Z },
                RelRotationDeg = new[] { rRot.X, rRot.Y, rRot.Z },
                RelScale = new[] { rScl.X, rScl.Y, rScl.Z }
            });
        }

        var bpJson = new
        {
            BlueprintName = name,
            BlueprintPackagePath = GetPakPackagePath(bpClass, name),
            Components = bpComps
        };
        var bpJsonPath = Path.Combine(outDir, "blueprint.json");
        File.WriteAllText(bpJsonPath, JsonSerializer.Serialize(bpJson, _jsonOpts));

        var manifestPath = WriteManifestAndQueue("Blueprint", name, GetPakPackagePath(bpClass, name), outDir,
            new Dictionary<string, string> { ["BlueprintJson"] = bpJsonPath });
        log?.Invoke($"[Export to Unreal] Exported Blueprint '{name}' ({bpComps.Count} mesh component(s), components only — no Kismet graph) -> {outDir}");
        return new ExportOutcome(true, "Blueprint", name, outDir, manifestPath, $"Exported Blueprint '{name}' ({bpComps.Count} components)");
    }

    public static USoundWave? ResolveSoundWave(UObject obj, IFileProvider? provider)
    {
        if (obj is USoundWave sw) return sw;
        if (obj.Owner is not null)
        {
            foreach (var exp in obj.Owner.GetExports())
            {
                if (exp is USoundWave direct) return direct;
                if (exp is USoundNodeWavePlayer wp)
                {
                    if (wp.SoundWave?.TryLoad<USoundWave>(out var loaded) == true && loaded is not null)
                        return loaded;
                    if (provider is not null && !string.IsNullOrEmpty(wp.SoundWaveAssetPtr.AssetPathName.Text))
                    {
                        var assetPath = wp.SoundWaveAssetPtr.AssetPathName.Text;
                        var dot = assetPath.IndexOf('.');
                        var pkgPath = dot > 0 ? assetPath[..dot] : assetPath;
                        if (provider.TryLoadPackageObject<USoundWave>(pkgPath, out var softSw))
                            return softSw;
                    }
                }
            }
        }
        return null;
    }

    public static ExportOutcome ExportSound(UObject obj, IFileProvider? provider, Action<string>? log = null)
    {
        var sw = ResolveSoundWave(obj, provider);
        if (sw is null)
            return new ExportOutcome(false, "Sound", obj.Name, "", "", $"Could not find USoundWave audio data in '{obj.Name}'");

        sw.Decode(true, out var audioFormat, out var data);
        if (data is null || data.Length == 0 || string.IsNullOrWhiteSpace(audioFormat))
            return new ExportOutcome(false, "Sound", obj.Name, "", "", $"Failed to decode sound '{obj.Name}' (format='{audioFormat}')");

        var name = SanitizeName(obj.Name);
        var outDir = PrepareExportDir("Sound", name);
        var ext = audioFormat.ToLowerInvariant();
        var audioFile = Path.Combine(outDir, $"{name}.{ext}");
        File.WriteAllBytes(audioFile, data);

        var soundJson = new
        {
            SoundName = name,
            PackagePath = GetPakPackagePath(obj, name),
            AudioFile = audioFile,
            AudioFormat = audioFormat.ToUpperInvariant()
        };
        var soundJsonPath = Path.Combine(outDir, "sound.json");
        File.WriteAllText(soundJsonPath, JsonSerializer.Serialize(soundJson, _jsonOpts));

        var manifestPath = WriteManifestAndQueue("Sound", name, GetPakPackagePath(obj, name), outDir,
            new Dictionary<string, string> { ["SoundJson"] = soundJsonPath });
        log?.Invoke($"[Export to Unreal] Exported Sound '{name}' ({audioFormat}, {data.Length} bytes) -> {outDir}");
        return new ExportOutcome(true, "Sound", name, outDir, manifestPath, $"Exported Sound '{name}' ({audioFormat})");
    }

    private sealed class ExportedTextureInfo
    {
        public string TextureJsonPath = "";
        public string ImageFile = "";
        public string RawSlicesFile = "";
        public string RawFormat = "";
        public string Kind = "Texture";
        public bool IsCube;
        public bool IsVolume;
        public bool IsVirtualTexture;
        public int SizeX;
        public int SizeY;
        public int SizeZ = 1;
        public int NumSlices = 1;
    }

    private static (string RawFile, string RawFormat) TrySaveRawSlices(CTexture decoded, string outPathBase, int expectedW, int expectedH, int numSlices)
    {
        if (numSlices <= 0 || expectedW <= 0 || expectedH <= 0 || decoded.Data.Length == 0)
            return ("", "");

        var pxCount = expectedW * expectedH * numSlices;
        if (decoded.PixelFormat == EPixelFormat.PF_FloatRGBA && decoded.Data.Length >= pxCount * 8)
        {
            var rawPath = outPathBase + ".rgba16f.bin";
            var buf = decoded.Data.Length == pxCount * 8 ? decoded.Data : decoded.Data[..(pxCount * 8)];
            File.WriteAllBytes(rawPath, buf);
            return (rawPath, "RGBA16F");
        }
        if (decoded.PixelFormat == EPixelFormat.PF_B8G8R8A8 && decoded.Data.Length >= pxCount * 4)
        {
            var rawPath = outPathBase + ".bgra8.bin";
            var buf = decoded.Data.Length == pxCount * 4 ? decoded.Data : decoded.Data[..(pxCount * 4)];
            File.WriteAllBytes(rawPath, buf);
            return (rawPath, "BGRA8");
        }
        if (decoded.PixelFormat == EPixelFormat.PF_R8G8B8A8 && decoded.Data.Length >= pxCount * 4)
        {
            var rawPath = outPathBase + ".bgra8.bin";
            var bgra = new byte[pxCount * 4];
            for (var i = 0; i < pxCount; i++)
            {
                var o = i * 4;
                bgra[o + 0] = decoded.Data[o + 2];
                bgra[o + 1] = decoded.Data[o + 1];
                bgra[o + 2] = decoded.Data[o + 0];
                bgra[o + 3] = decoded.Data[o + 3];
            }
            File.WriteAllBytes(rawPath, bgra);
            return (rawPath, "BGRA8");
        }
        return ("", "");
    }

    private static ExportedTextureInfo? WriteTextureFiles(UTexture tex, string outDir, string? nameOverride = null)
    {
        Directory.CreateDirectory(outDir);
        var isCube = tex is UTextureCube || tex.ExportType.Equals("TextureCube", StringComparison.OrdinalIgnoreCase);
        var isVolume = tex is UVolumeTexture || tex.ExportType.Equals("VolumeTexture", StringComparison.OrdinalIgnoreCase);
        var isVirtual = tex.ExportType.Contains("VirtualTexture", StringComparison.OrdinalIgnoreCase) ||
                        tex.GetOrDefault("VirtualTextureStreaming", false);
        var kind = isCube ? "TextureCube" : (isVolume ? "VolumeTexture" : "Texture");
        var name = SanitizeName(string.IsNullOrWhiteSpace(nameOverride) ? tex.Name : nameOverride);

        var decoded = tex.Decode(ExplorerBridge.ToExportOptions());
        if (decoded is null)
            return null;

        var imgFile = Path.Combine(outDir, $"{name}.png");
        using (var img = decoded.ToImage())
        {
            img.SaveAsPng(imgFile);
        }

        var sizeX = tex.PlatformData?.SizeX ?? decoded.Width;
        var sizeY = tex.PlatformData?.SizeY ?? (isCube ? decoded.Height / 6 : decoded.Height);
        var sizeZ = 1;
        var numSlices = 1;
        if (isCube)
        {
            numSlices = 6;
            sizeX = decoded.Width;
            sizeY = decoded.Height >= 6 ? decoded.Height / 6 : decoded.Height;
        }
        else if (isVolume)
        {
            var mip0 = tex.PlatformData?.Mips?.FirstOrDefault();
            var slices = mip0?.SizeZ > 1 ? mip0.SizeZ : (tex.PlatformData?.GetNumSlices() ?? 1);
            if (slices <= 1 && sizeY > 0 && decoded.Height > sizeY)
                slices = Math.Max(1, decoded.Height / sizeY);
            numSlices = Math.Max(1, slices);
            sizeZ = numSlices;
            sizeX = decoded.Width;
            sizeY = numSlices > 0 ? decoded.Height / numSlices : decoded.Height;
        }

        var rawFile = "";
        var rawFormat = "";
        if (isCube || isVolume || decoded.PixelFormat == EPixelFormat.PF_FloatRGBA)
        {
            (rawFile, rawFormat) = TrySaveRawSlices(decoded, Path.Combine(outDir, name), sizeX, sizeY, numSlices);
        }

        var srgb = tex.GetOrDefault("SRGB", true);
        var comp = tex.Properties.FirstOrDefault(p => p.Name.Text == "CompressionSettings")?.Tag?.GenericValue?.ToString() ?? "";
        var addrX = tex.Properties.FirstOrDefault(p => p.Name.Text == "AddressX")?.Tag?.GenericValue?.ToString() ?? "";
        var addrY = tex.Properties.FirstOrDefault(p => p.Name.Text == "AddressY")?.Tag?.GenericValue?.ToString() ?? "";
        var addrZ = tex is UVolumeTexture vt ? vt.AddressMode.ToString() : "";
        var filter = tex.Properties.FirstOrDefault(p => p.Name.Text == "Filter")?.Tag?.GenericValue?.ToString() ?? "";
        var texJson = new
        {
            TextureName = name,
            ExportType = tex.ExportType,
            PackagePath = GetPakPackagePath(tex, name),
            ImageFile = imgFile,
            RawSlicesFile = rawFile,
            RawFormat = rawFormat,
            SRGB = srgb,
            CompressionSettings = comp,
            AddressX = addrX,
            AddressY = addrY,
            AddressZ = addrZ,
            Filter = filter,
            IsCube = isCube,
            IsVolume = isVolume,
            IsVirtualTexture = isVirtual,
            IsHDR = tex.IsHDR || rawFormat == "RGBA16F",
            SizeX = sizeX,
            SizeY = sizeY,
            SizeZ = sizeZ,
            NumSlices = numSlices
        };
        var texJsonPath = Path.Combine(outDir, "texture.json");
        File.WriteAllText(texJsonPath, JsonSerializer.Serialize(texJson, _jsonOpts));

        return new ExportedTextureInfo
        {
            TextureJsonPath = texJsonPath,
            ImageFile = imgFile,
            RawSlicesFile = rawFile,
            RawFormat = rawFormat,
            Kind = kind,
            IsCube = isCube,
            IsVolume = isVolume,
            IsVirtualTexture = isVirtual,
            SizeX = sizeX,
            SizeY = sizeY,
            SizeZ = sizeZ,
            NumSlices = numSlices
        };
    }

    public static ExportOutcome ExportTextureAsset(UTexture tex, Action<string>? log = null)
    {
        var isCube = tex is UTextureCube || tex.ExportType.Equals("TextureCube", StringComparison.OrdinalIgnoreCase);
        var isVolume = tex is UVolumeTexture || tex.ExportType.Equals("VolumeTexture", StringComparison.OrdinalIgnoreCase);
        var kind = isCube ? "TextureCube" : (isVolume ? "VolumeTexture" : "Texture");
        var name = SanitizeName(tex.Name);
        var outDir = PrepareExportDir(kind, name);

        var info = WriteTextureFiles(tex, outDir, name);
        if (info is null)
            return new ExportOutcome(false, kind, name, "", "", $"Failed to decode {tex.ExportType} '{tex.Name}'");

        var manifestPath = WriteManifestAndQueue(kind, name, GetPakPackagePath(tex, name), outDir,
            new Dictionary<string, string> { ["TextureJson"] = info.TextureJsonPath });
        log?.Invoke($"[Export to Unreal] Exported {kind} '{name}' ({tex.ExportType}, {info.SizeX}x{info.SizeY}x{info.SizeZ}, slices={info.NumSlices}, raw={info.RawFormat}, VT={info.IsVirtualTexture}) -> {outDir}");
        return new ExportOutcome(true, kind, name, outDir, manifestPath, $"Exported {kind} '{name}'");
    }

    private static object SerializeRichCurve(FRichCurve? curve)
    {
        var c = curve ?? new FRichCurve();
        return new
        {
            DefaultValue = c.DefaultValue,
            PreInfinityExtrap = c.PreInfinityExtrap.ToString(),
            PostInfinityExtrap = c.PostInfinityExtrap.ToString(),
            Keys = (c.Keys ?? []).Select(k => new
            {
                Time = k.Time,
                Value = k.Value,
                ArriveTangent = k.ArriveTangent,
                ArriveTangentWeight = k.ArriveTangentWeight,
                LeaveTangent = k.LeaveTangent,
                LeaveTangentWeight = k.LeaveTangentWeight,
                InterpMode = k.InterpMode.ToString(),
                TangentMode = k.TangentMode.ToString(),
                TangentWeightMode = k.TangentWeightMode.ToString()
            }).ToArray()
        };
    }

    private static FRichCurve[] ExtractCurvesFromObject(UObject obj, int expectedCount)
    {
        var list = new List<FRichCurve>(expectedCount);
        foreach (var prop in obj.Properties)
        {
            if (prop.Tag?.GenericValue is CUE4Parse.UE4.Assets.Objects.FScriptStruct { StructType: CUE4Parse.UE4.Assets.Objects.FStructFallback fallback })
            {
                if (prop.Name.Text is "FloatCurve" or "FloatCurves" ||
                    fallback.Properties.Any(p => p.Name.Text is "Keys" or "PreInfinityExtrap" or "PostInfinityExtrap"))
                {
                    list.Add(new FRichCurve(fallback));
                    if (list.Count == expectedCount) break;
                }
            }
        }
        while (list.Count < expectedCount)
            list.Add(new FRichCurve());
        return list.ToArray();
    }

    private static string WriteCurveFiles(UObject curveObj, string outDir)
    {
        Directory.CreateDirectory(outDir);
        var kind = curveObj switch
        {
            UCurveLinearColor => "CurveLinearColor",
            UCurveVector => "CurveVector",
            UCurveFloat => "CurveFloat",
            _ => curveObj.ExportType
        };
        var expectedCurves = kind switch
        {
            "CurveLinearColor" => 4,
            "CurveVector" => 3,
            _ => 1
        };
        var curves = ExtractCurvesFromObject(curveObj, expectedCurves);
        var payload = new
        {
            Name = SanitizeName(curveObj.Name),
            CurveType = kind,
            PackagePath = GetPakPackagePath(curveObj),
            Curves = curves.Select(SerializeRichCurve).ToArray(),
            AdjustHue = curveObj.GetOrDefault<float>("AdjustHue"),
            AdjustSaturation = curveObj.GetOrDefault("AdjustSaturation", 1f),
            AdjustBrightness = curveObj.GetOrDefault("AdjustBrightness", 1f),
            AdjustBrightnessCurve = curveObj.GetOrDefault("AdjustBrightnessCurve", 1f),
            AdjustVibrance = curveObj.GetOrDefault<float>("AdjustVibrance"),
            AdjustMinAlpha = curveObj.GetOrDefault<float>("AdjustMinAlpha"),
            AdjustMaxAlpha = curveObj.GetOrDefault("AdjustMaxAlpha", 1f)
        };
        var jsonPath = Path.Combine(outDir, "curve.json");
        File.WriteAllText(jsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        return jsonPath;
    }

    public static ExportOutcome ExportCurveAsset(UObject curveObj, Action<string>? log = null)
    {
        var kind = curveObj switch
        {
            UCurveLinearColor => "CurveLinearColor",
            UCurveVector => "CurveVector",
            UCurveFloat => "CurveFloat",
            _ => curveObj.ExportType
        };
        var name = SanitizeName(curveObj.Name);
        var outDir = PrepareExportDir(kind, name);
        var jsonPath = WriteCurveFiles(curveObj, outDir);
        var manifestPath = WriteManifestAndQueue(kind, name, GetPakPackagePath(curveObj), outDir,
            new Dictionary<string, string> { ["CurveJson"] = jsonPath });
        log?.Invoke($"[Export to Unreal] Exported {kind} '{name}' -> {outDir}");
        return new ExportOutcome(true, kind, name, outDir, manifestPath, $"Exported {kind} '{name}'");
    }

    private static string WriteCurveAtlasFiles(UObject atlasObj, string outDir)
    {
        Directory.CreateDirectory(outDir);
        var texSize = atlasObj.GetOrDefault("TextureSize", 256u);
        var disableAdj = atlasObj.GetOrDefault("bDisableAllAdjustments", false);
        var gradRefs = atlasObj.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex[]>("GradientCurves") ?? [];
        var curvesDir = Path.Combine(outDir, "Curves");
        var gradients = new List<object>();
        for (var i = 0; i < gradRefs.Length; i++)
        {
            var gIdx = gradRefs[i];
            if (gIdx is not { IsNull: false } || gIdx.Load() is not UObject gCurve)
            {
                gradients.Add(new { Index = i, CurveJson = "", PackagePath = "", Name = "" });
                continue;
            }
            var cDir = Path.Combine(curvesDir, $"{i}_{SanitizeName(gCurve.Name)}");
            var cJson = WriteCurveFiles(gCurve, cDir);
            gradients.Add(new
            {
                Index = i,
                Name = SanitizeName(gCurve.Name),
                PackagePath = GetPakPackagePath(gCurve),
                CurveJson = cJson
            });
        }

        // Also export baked texture preview as fallback info if needed
        var payload = new
        {
            Name = SanitizeName(atlasObj.Name),
            PackagePath = GetPakPackagePath(atlasObj),
            TextureSize = texSize,
            bDisableAllAdjustments = disableAdj,
            GradientCurves = gradients
        };
        var jsonPath = Path.Combine(outDir, "curve_atlas.json");
        File.WriteAllText(jsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        return jsonPath;
    }

    private static bool IsRenderTargetObject(UObject obj) =>
        obj is UTextureRenderTarget || obj.ExportType.Contains("RenderTarget", StringComparison.OrdinalIgnoreCase);

    private static string WriteRenderTargetFiles(UObject rtObj, string outDir, string? nameOverride = null)
    {
        Directory.CreateDirectory(outDir);
        var name = SanitizeName(string.IsNullOrWhiteSpace(nameOverride) ? rtObj.Name : nameOverride);
        var exportType = rtObj.ExportType;
        var clearColor = rtObj.GetOrDefault("ClearColor", new CUE4Parse.UE4.Objects.Core.Math.FLinearColor(0f, 0f, 0f, 1f));
        string EnumProp(string propName, string fallback = "") =>
            rtObj.Properties.FirstOrDefault(p => p.Name.Text == propName)?.Tag?.GenericValue?.ToString() ?? fallback;
        var rtFmt = EnumProp("RenderTargetFormat");
        if (string.IsNullOrWhiteSpace(rtFmt) && exportType.Contains("2D", StringComparison.OrdinalIgnoreCase))
            rtFmt = "RTF_RGBA16f";
        var payload = new
        {
            Name = name,
            ExportType = exportType,
            PackagePath = GetPakPackagePath(rtObj, name),
            SizeX = Math.Max(1, rtObj.GetOrDefault("SizeX", 256)),
            SizeY = Math.Max(1, rtObj.GetOrDefault("SizeY", 256)),
            Slices = Math.Max(1, rtObj.GetOrDefault("Slices", 1)),
            SizeZ = Math.Max(1, rtObj.GetOrDefault("SizeZ", 1)),
            RenderTargetFormat = rtFmt,
            OverrideFormat = EnumProp("OverrideFormat"),
            ClearColor = new[] { clearColor.R, clearColor.G, clearColor.B, clearColor.A },
            SRGB = rtObj.GetOrDefault("SRGB", false),
            bAutoGenerateMips = rtObj.GetOrDefault("bAutoGenerateMips", false),
            bGPUSharedFlag = rtObj.GetOrDefault("bGPUSharedFlag", false),
            bSupportsUAV = rtObj.GetOrDefault("bSupportsUAV", false),
            bCanCreateUAV = rtObj.GetOrDefault("bCanCreateUAV", false),
            bForceLinearGamma = rtObj.GetOrDefault("bForceLinearGamma", false),
            TargetGamma = rtObj.GetOrDefault("TargetGamma", 0f),
            AddressX = EnumProp("AddressX"),
            AddressY = EnumProp("AddressY"),
            Filter = EnumProp("Filter"),
            LODGroup = EnumProp("LODGroup"),
            MipsSamplerFilter = EnumProp("MipsSamplerFilter"),
            MipsAddressU = EnumProp("MipsAddressU"),
            MipsAddressV = EnumProp("MipsAddressV")
        };
        var jsonPath = Path.Combine(outDir, "render_target.json");
        File.WriteAllText(jsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        return jsonPath;
    }

    public static ExportOutcome ExportRenderTargetAsset(UObject rtObj, Action<string>? log = null)
    {
        var name = SanitizeName(rtObj.Name);
        var kind = rtObj.ExportType.Contains("Cube", StringComparison.OrdinalIgnoreCase) ? "TextureRenderTargetCube"
            : rtObj.ExportType.Contains("2DArray", StringComparison.OrdinalIgnoreCase) ? "TextureRenderTarget2DArray"
            : rtObj.ExportType.Contains("Volume", StringComparison.OrdinalIgnoreCase) ? "TextureRenderTargetVolume"
            : rtObj.ExportType.Contains("Canvas", StringComparison.OrdinalIgnoreCase) ? "CanvasRenderTarget2D"
            : "TextureRenderTarget2D";
        var outDir = PrepareExportDir(kind, name);
        var jsonPath = WriteRenderTargetFiles(rtObj, outDir, name);
        var manifestPath = WriteManifestAndQueue(kind, name, GetPakPackagePath(rtObj, name), outDir,
            new Dictionary<string, string> { ["RenderTargetJson"] = jsonPath });
        log?.Invoke($"[Export to Unreal] Exported {kind} '{name}' -> {outDir}");
        return new ExportOutcome(true, kind, name, outDir, manifestPath, $"Exported {kind} '{name}'");
    }

    public static ExportOutcome ExportCurveAtlasAsset(UObject atlasObj, Action<string>? log = null)
    {
        var name = SanitizeName(atlasObj.Name);
        var outDir = PrepareExportDir("CurveLinearColorAtlas", name);
        var jsonPath = WriteCurveAtlasFiles(atlasObj, outDir);
        var manifestPath = WriteManifestAndQueue("CurveLinearColorAtlas", name, GetPakPackagePath(atlasObj), outDir,
            new Dictionary<string, string> { ["CurveAtlasJson"] = jsonPath });
        log?.Invoke($"[Export to Unreal] Exported CurveLinearColorAtlas '{name}' -> {outDir}");
        return new ExportOutcome(true, "CurveLinearColorAtlas", name, outDir, manifestPath, $"Exported CurveLinearColorAtlas '{name}'");
    }

    public static ExportOutcome ExportMaterialFunction(UObject mfObj, IFileProvider provider, Action<string>? log = null)
    {
        ArgumentNullException.ThrowIfNull(mfObj);
        ArgumentNullException.ThrowIfNull(provider);

        var name = SanitizeName(mfObj.Name);
        var outDir = PrepareExportDir("MaterialFunction", name);
        var pakPath = GetPakPackagePath(mfObj, mfObj.Name);
        if (!pakPath.EndsWith(".uasset", StringComparison.OrdinalIgnoreCase))
            pakPath += ".uasset";

        var mined = MaterialFunctionMiner.Mine(provider, mfObj, pakPath, log);
        var jsonPath = Path.Combine(outDir, "material_function.json");
        File.WriteAllText(jsonPath, JsonSerializer.Serialize(mined, _jsonOpts));

        if (!string.IsNullOrWhiteSpace(mined.PinpointedDxbcAsm))
            File.WriteAllText(Path.Combine(outDir, "function_snippet.asm"), mined.PinpointedDxbcAsm);

        var manifestPath = WriteManifestAndQueue("MaterialFunction", name, pakPath, outDir,
            new Dictionary<string, string> { ["MaterialFunctionJson"] = jsonPath });

        log?.Invoke($"[Export to Unreal] Exported MaterialFunction '{name}' ({mined.Confidence}, callers={mined.Callers.Count}) -> {outDir}");
        return new ExportOutcome(true, "MaterialFunction", name, outDir, manifestPath, $"Exported MaterialFunction '{name}' ({mined.Confidence})");
    }

    public static ExportOutcome ExportObject(UObject obj, IFileProvider? provider, Action<string>? log = null)
    {
        ArgumentNullException.ThrowIfNull(obj);
        try
        {
            return obj switch
            {
                UStaticMesh sm => ExportStaticMesh(sm, log),
                USkeletalMesh skm => ExportSkeletalMesh(skm, log),
                UCurveLinearColorAtlas atlas => ExportCurveAtlasAsset(atlas, log),
                _ when obj.ExportType.Equals("CurveLinearColorAtlas", StringComparison.OrdinalIgnoreCase) => ExportCurveAtlasAsset(obj, log),
                UCurveLinearColor or UCurveVector or UCurveFloat => ExportCurveAsset(obj, log),
                _ when obj.ExportType is "CurveLinearColor" or "CurveVector" or "CurveFloat" => ExportCurveAsset(obj, log),
                UTextureRenderTarget rt => ExportRenderTargetAsset(rt, log),
                _ when IsRenderTargetObject(obj) => ExportRenderTargetAsset(obj, log),
                UTexture tex => ExportTextureAsset(tex, log),
                UFont font => ExportFontAsset(font, provider, log),
                UFontFace face => ExportFontFaceAsset(face, provider, log),
                CUE4Parse.GameTypes.FN.Assets.Exports.DataAssets.UBuildingTextureData btd => ExportBuildingTextureData(btd, log),
                _ when obj.ExportType.Equals("BuildingTextureData", StringComparison.OrdinalIgnoreCase) => ExportBuildingTextureData(obj, log),
                UUnrealMaterial mat => ExportMaterial(new MaterialAsset(mat), log),
                UWorld world when provider is not null => ExportWorld(world, provider, log),
                USoundWave or USoundCue => ExportSound(obj, provider, log),
                _ when obj.ExportType.Contains("MaterialFunction", StringComparison.OrdinalIgnoreCase) && provider is not null => ExportMaterialFunction(obj, provider, log),
                _ when obj.ExportType is "NiagaraParameterCollection" => ExportNiagaraParameterCollection(obj, provider, log),
                _ when obj.ExportType is "NiagaraParameterCollectionInstance" => ExportNiagaraParameterCollectionInstance(obj, provider, log),
                _ when obj.ExportType is "NiagaraSystem" or "NiagaraEmitter" => ExportNiagara(obj, log),
                _ when obj.ExportType is "ParticleSystem" => ExportCascade(obj, log),
                _ when obj.ExportType is "LevelSequence" or "TemplateSequence" => ExportLevelSequence(obj, provider, log),
                _ when obj.ExportType is "WidgetBlueprintGeneratedClass" => ExportWidget(obj, provider, log),
                UBlueprintGeneratedClass bpClass => ExportBlueprint(bpClass, log),
                _ => new ExportOutcome(false, obj.ExportType, obj.Name, "", "", $"Unsupported asset type for Unreal export: {obj.ExportType}")
            };
        }
        catch (Exception ex)
        {
            return new ExportOutcome(false, obj.ExportType, obj.Name, "", "", $"Export failed for {obj.Name}: {ex.Message}");
        }
    }

    private sealed class SharedTextureCache
    {
        public string TexDir { get; }
        public Dictionary<string, (string TexKey, string PngPath, string? TexJsonPath)> ByLookupKey { get; } = new(StringComparer.OrdinalIgnoreCase);
        public Dictionary<string, string> LookupKeyByTexKey { get; } = new(StringComparer.OrdinalIgnoreCase);

        public SharedTextureCache(string texDir)
        {
            TexDir = texDir;
            Directory.CreateDirectory(texDir);
        }

        public string ResolveOrReserveKey(string lookupKey, string rawTexName)
        {
            if (ByLookupKey.TryGetValue(lookupKey, out var existing))
                return existing.TexKey;
            var baseKey = SanitizeName(rawTexName);
            var key = baseKey;
            if (LookupKeyByTexKey.TryGetValue(key, out var otherLookup) &&
                !string.Equals(otherLookup, lookupKey, StringComparison.OrdinalIgnoreCase))
            {
                key = $"{baseKey}__{ShortHash6(lookupKey)}";
            }
            LookupKeyByTexKey[key] = lookupKey;
            return key;
        }
    }

    private static readonly AsyncLocal<SharedTextureCache?> _sharedTexCache = new();

    private sealed class SharedTextureCacheScope : IDisposable
    {
        private readonly SharedTextureCache? _prev;
        private readonly bool _owns;

        public SharedTextureCacheScope(string texDir)
        {
            _prev = _sharedTexCache.Value;
            if (_prev is null)
            {
                _sharedTexCache.Value = new SharedTextureCache(texDir);
                _owns = true;
            }
        }

        public void Dispose()
        {
            if (_owns)
                _sharedTexCache.Value = _prev;
        }
    }

    private static SharedTextureCacheScope BeginSharedTextureCache(string texDir) => new(texDir);

    public static ExportOutcome ExportLoadedScene(WorldScene scene, Action<string>? log = null, IFileProvider? provider = null)
    {
        ArgumentNullException.ThrowIfNull(scene);
        var sw = System.Diagnostics.Stopwatch.StartNew();
        var safeName = SanitizeName(scene.WorldName);
        var outDir = PrepareExportDir("World", safeName);
        var worldJsonPath = Path.Combine(outDir, "world.json");
        var meshesDir = Path.Combine(outDir, "Meshes");
        var skeletalMeshesDir = Path.Combine(outDir, "SkeletalMeshes");
        var matsDir = Path.Combine(outDir, "Materials");
        var niagaraDir = Path.Combine(outDir, "Niagara");
        var landscapesDir = Path.Combine(outDir, "Landscapes");
        var sharedTexDir = Path.Combine(outDir, "Textures");
        Directory.CreateDirectory(meshesDir);
        Directory.CreateDirectory(skeletalMeshesDir);
        Directory.CreateDirectory(matsDir);
        Directory.CreateDirectory(niagaraDir);
        Directory.CreateDirectory(landscapesDir);

        using var _texCacheScope = BeginSharedTextureCache(sharedTexDir);
        var sharedTexCache = _sharedTexCache.Value;

        var exportedMeshes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var exportedSkeletalMeshes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var exportedMaterials = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var exportedNiagaras = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var landscapeComponents = new List<(SceneLandscape Node, Matrix4x4 WorldMat, Vector3 LocCm, Vector3 RotDeg, Vector3 Scl)>();

        string EnsureMeshExported(UStaticMesh sm)
        {
            var key = sm.GetPathName();
            if (exportedMeshes.TryGetValue(key, out var existing))
                return existing;
            var mSafe = SanitizeName(sm.Name);
            var mDir = Path.Combine(meshesDir, mSafe);
            Directory.CreateDirectory(mDir);
            var mJson = WriteStaticMeshFiles(sm, mDir, matsDir, exportedMaterials);
            exportedMeshes[key] = mJson;
            return mJson;
        }

        string EnsureSkeletalMeshExported(USkeletalMesh skm)
        {
            var key = skm.GetPathName();
            if (exportedSkeletalMeshes.TryGetValue(key, out var existing))
                return existing;
            var sSafe = SanitizeName(skm.Name);
            var sDir = Path.Combine(skeletalMeshesDir, sSafe);
            Directory.CreateDirectory(sDir);
            var (meshJson, _, _, _, _, _) = WriteSkeletalMeshFiles(skm, sDir, matAsset =>
            {
                var j = EnsureMaterialExported(matAsset);
                return (j, "");
            });
            exportedSkeletalMeshes[key] = meshJson;
            return meshJson;
        }

        string EnsureMaterialExported(MaterialAsset matAsset)
        {
            var key = matAsset.CookedMaterial?.GetPathName() ?? matAsset.Name;
            if (exportedMaterials.TryGetValue(key, out var existing))
                return existing;
            var (mJson, _) = GetOrExportMaterialFiles(matAsset, matsDir);
            exportedMaterials[key] = mJson;
            return mJson;
        }

        // Light function material (+ scale / fade / disabled brightness) of any light component
        void ExportLightFunction(SceneObject light, Dictionary<string, object?> entry)
        {
            if (light.SourceObject is not { } comp)
                return;
            try
            {
                var lfIdx = UnrealSpace.GetInherited<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>(comp, "LightFunctionMaterial", null);
                if (lfIdx is null || lfIdx.IsNull || !lfIdx.TryLoad(out var lfExport) || lfExport is not UUnrealMaterial lfMat)
                    return;
                entry["LightFunctionMaterialJson"] = EnsureMaterialExported(new MaterialAsset(lfMat));
                entry["LightFunctionMaterialName"] = lfMat.Name;
                var scale = UnrealSpace.GetInherited(comp, "LightFunctionScale", new CUE4Parse.UE4.Objects.Core.Math.FVector(1024f, 1024f, 1024f));
                entry["LightFunctionScale"] = new[] { scale.X, scale.Y, scale.Z };
                entry["LightFunctionFadeDistance"] = UnrealSpace.GetInherited(comp, "LightFunctionFadeDistance", 100000f);
                entry["DisabledBrightness"] = UnrealSpace.GetInherited(comp, "DisabledBrightness", 0.5f);
            }
            catch (Exception e)
            {
                log?.Invoke($"[Export to Unreal] Light function of '{light.Name}' could not be exported: {e.Message}");
            }
        }

        var actors = new List<object>();
        var consumedByBlueprint = new HashSet<SceneObject>();
        static (Vector3 LocCm, Vector3 RotDeg, Vector3 Scl) ExtractWorldTransform(SceneObject obj, Matrix4x4 worldMat)
        {
            var locCm = obj.WorldLocationCm;
            var rotDeg = obj.RotationDeg;
            var scl = obj.Scale;

            var needsDecompose = obj.OverrideLocalMatrix is not null || obj.AttachSocketMatrix is not null;
            for (var p = obj.Parent; p is not null && !needsDecompose; p = p.Parent)
            {
                if (p.OverrideLocalMatrix is not null || p.AttachSocketMatrix is not null ||
                    p.RotationDeg != Vector3.Zero || p.Scale != Vector3.One)
                {
                    needsDecompose = true;
                }
            }
            if (needsDecompose && Matrix4x4.Decompose(worldMat, out var wScl, out var wRot, out var wTrans))
            {
                locCm = new Vector3(wTrans.X, wTrans.Z, wTrans.Y) * 100f;
                scl = new Vector3(wScl.X, wScl.Z, wScl.Y);
                var uRot = UnrealSpace.ToUnrealQuat(Quaternion.Normalize(wRot)).Rotator();
                rotDeg = new Vector3(uRot.Pitch, uRot.Yaw, uRot.Roll);
            }
            return (locCm, rotDeg, scl);
        }

        void Collect(SceneObject node)
        {
            if (consumedByBlueprint.Contains(node))
            {
                // Still recurse so lights (with light functions), decals, niagaras, and nested actors attached to Blueprint meshes are exported.
                foreach (var child in node.Children)
                    Collect(child);
                return;
            }
            var nodeWorld = node.WorldMatrix;
            var (wLoc, wRot, wScl) = ExtractWorldTransform(node, nodeWorld);

            // If this node is a Blueprint actor (ClassName ends with "_C") that owns SceneMesh components,
            // export it as a single Blueprint actor with relative mesh components instead of loose StaticMeshActors.
            if (node is not SceneMesh && node is not SceneSkeletalMesh && node is not SceneNiagara && node is not LocalLightComponent && node is not SceneCapture && node is not SceneCamera &&
                node.ClassName.EndsWith("_C", StringComparison.OrdinalIgnoreCase) &&
                node.Children.Count > 0)
            {
                var bpMeshChildren = new List<SceneMesh>();
                void GatherBpMeshes(SceneObject cur)
                {
                    foreach (var ch in cur.Children)
                    {
                        if (ch is SceneMesh csm)
                        {
                            bpMeshChildren.Add(csm);
                            consumedByBlueprint.Add(csm);
                        }
                        if (!ch.ClassName.EndsWith("_C", StringComparison.OrdinalIgnoreCase)) GatherBpMeshes(ch);
                    }
                }
                GatherBpMeshes(node);

                if (bpMeshChildren.Count > 0)
                {
                    // Many Blueprint actors store their world transform on their RootComponent (first mesh child)
                    // while the actor node itself has Identity matrix. Put the world transform on the Blueprint actor
                    // and keep internal components in local blueprint space (primary mesh at 0,0,0).
                    var bpWorld = (wLoc.LengthSquared() < 1e-4f) ? bpMeshChildren[0].WorldMatrix : nodeWorld;
                    Vector3 bpLoc = wLoc, bpRot = wRot, bpScl = wScl;
                    if (Matrix4x4.Decompose(bpWorld, out var bS, out var bR, out var bT))
                    {
                        bpLoc = new Vector3(bT.X, bT.Z, bT.Y) * 100f;
                        bpScl = new Vector3(bS.X, bS.Z, bS.Y);
                        var buR = UnrealSpace.ToUnrealQuat(Quaternion.Normalize(bR)).Rotator();
                        bpRot = new Vector3(buR.Pitch, buR.Yaw, buR.Roll);
                    }
                    Matrix4x4.Invert(bpWorld, out var invActorWorld);
                    var bpComps = new List<object>(bpMeshChildren.Count);
                    foreach (var csm in bpMeshChildren)
                    {
                        var relMat = csm.WorldMatrix * invActorWorld;
                        Vector3 rLoc = Vector3.Zero, rRot = Vector3.Zero, rScl = Vector3.One;
                        if (Matrix4x4.Decompose(relMat, out var rs, out var rq, out var rt))
                        {
                            rLoc = new Vector3(rt.X, rt.Z, rt.Y) * 100f;
                            rScl = new Vector3(rs.X, rs.Z, rs.Y);
                            var ur = UnrealSpace.ToUnrealQuat(Quaternion.Normalize(rq)).Rotator();
                            rRot = new Vector3(ur.Pitch, ur.Yaw, ur.Roll);
                        }
                        if (rLoc.LengthSquared() < 1e-3f) rLoc = Vector3.Zero;
                        if (rRot.LengthSquared() < 1e-3f) rRot = Vector3.Zero;
                        if ((rScl - Vector3.One).LengthSquared() < 1e-4f) rScl = Vector3.One;
                        bpComps.Add(new
                        {
                            CompName = csm.Name,
                            MeshName = csm.Mesh.Name,
                            MeshJson = EnsureMeshExported(csm.Mesh),
                            Materials = csm.Materials.Select(m => m is not null ? EnsureMaterialExported(m) : null).ToArray(),
                            RelLocationCm = new[] { rLoc.X, rLoc.Y, rLoc.Z },
                            RelRotationDeg = new[] { rRot.X, rRot.Y, rRot.Z },
                            RelScale = new[] { rScl.X, rScl.Y, rScl.Z }
                        });
                    }

                    var bpName = node.ClassName.EndsWith("_C", StringComparison.OrdinalIgnoreCase)
                        ? node.ClassName[..^2]
                        : node.ClassName;
                    var bpPkgPath = node.SourceObject?.Class is { } clsObj
                        ? ResolvePakPackagePath(provider, clsObj.GetPathName(), bpName)
                        : bpName;

                    actors.Add(new Dictionary<string, object?>
                    {
                        ["Type"] = "Blueprint",
                        ["Name"] = node.Name,
                        ["ClassName"] = node.ClassName,
                        ["BlueprintName"] = bpName,
                        ["BlueprintPackagePath"] = bpPkgPath,
                        ["IsVisible"] = node.IsVisible,
                        ["LocationCm"] = new[] { bpLoc.X, bpLoc.Y, bpLoc.Z },
                        ["RotationDeg"] = new[] { bpRot.X, bpRot.Y, bpRot.Z },
                        ["Scale"] = new[] { bpScl.X, bpScl.Y, bpScl.Z },
                        ["Components"] = bpComps
                    });

                    // Recurse into all children (including consumed meshes so attached lights/niagaras/decals are exported)
                    foreach (var ch in node.Children)
                        Collect(ch);
                    return;
                }
            }

            // Use the owning Actor's name instead of generic component names like "StaticMeshComponent0"
            var actorDisplayName = node.Name;
            static bool IsGenericComponentName(string name) =>
                name.StartsWith("StaticMeshComponent", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("InstancedStaticMeshComponent", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("HierarchicalInstancedStaticMeshComponent", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("SkeletalMeshComponent", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("CaptureComponent", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("CameraComponent", StringComparison.OrdinalIgnoreCase) ||
                name.StartsWith("CineCameraComponent", StringComparison.OrdinalIgnoreCase) ||
                name.Equals("Mesh", StringComparison.OrdinalIgnoreCase);

            static string? ActorNameFromPath(string path, string componentName)
            {
                if (string.IsNullOrEmpty(path)) return null;
                var colon = path.LastIndexOf(':');
                var tail = colon >= 0 ? path[(colon + 1)..] : path;
                var parts = tail.Split('.');
                if (parts.Length >= 2 && parts[^1].Equals(componentName, StringComparison.OrdinalIgnoreCase) &&
                    !parts[^2].Equals("PersistentLevel", StringComparison.OrdinalIgnoreCase))
                    return parts[^2];
                return null;
            }

            if (IsGenericComponentName(actorDisplayName))
            {
                if (node.Parent is { Name.Length: > 0 } parentObj &&
                    !parentObj.ClassName.Equals("LevelStreaming", StringComparison.OrdinalIgnoreCase))
                {
                    actorDisplayName = IsGenericComponentName(parentObj.Name)
                        ? ActorNameFromPath(node.Path, node.Name) ?? parentObj.Name
                        : parentObj.Name;
                }
                else
                {
                    actorDisplayName = ActorNameFromPath(node.Path, node.Name) ?? actorDisplayName;
                }
            }
            else if (node is SceneSkeletalMesh && node.Parent is SceneSkeletalMesh parentSk)
            {
                // Character parts (Head, Backpack, ...) hang off the actor's body skeletal component; give each
                // imported actor a unique label made from the owning character actor and part name.
                var ownerLabel = IsGenericComponentName(parentSk.Name) ? parentSk.Parent?.Name : parentSk.Name;
                if (!string.IsNullOrWhiteSpace(ownerLabel) && !ownerLabel.Equals("LevelStreaming", StringComparison.OrdinalIgnoreCase))
                {
                    var derived = IsGenericComponentName(parentSk.Name) ? ActorNameFromPath(parentSk.Path, parentSk.Name) : null;
                    actorDisplayName = $"{derived ?? ownerLabel}_{node.Name}";
                }
            }

            var entry = new Dictionary<string, object?>
            {
                ["Name"] = actorDisplayName,
                ["ClassName"] = node.ClassName,
                ["Path"] = node.Path,
                ["IsVisible"] = node.IsVisible,
                ["LocationCm"] = new[] { wLoc.X, wLoc.Y, wLoc.Z },
                ["RotationDeg"] = new[] { wRot.X, wRot.Y, wRot.Z },
                ["Scale"] = new[] { wScl.X, wScl.Y, wScl.Z }
            };

            switch (node)
            {
                case SceneMesh sm:
                    var meshPathStr = sm.Mesh.GetPathName();
                    // Skip editor-only landscape spline visualization tubes (310+ on Apollo!)
                    if (meshPathStr.Contains("/Engine/EditorLandscapeResources/SplineEditorMesh", StringComparison.OrdinalIgnoreCase) ||
                        sm.Mesh.Name.Equals("SplineEditorMesh", StringComparison.OrdinalIgnoreCase))
                        break;
                    if (sm.ClassName.Equals("SplineMeshComponent", StringComparison.OrdinalIgnoreCase) && sm.SourceObject is { } spObj)
                    {
                        entry["Type"] = "SplineMesh";
                        if (spObj.TryGetValue(out CUE4Parse.UE4.Assets.Objects.FStructFallback spParams, "SplineParams"))
                        {
                            var spDict = new Dictionary<string, object?>();
                            if (spParams.TryGetValue(out CUE4Parse.UE4.Objects.Core.Math.FVector sPos, "StartPos")) spDict["StartPos"] = new[] { sPos.X, sPos.Y, sPos.Z };
                            if (spParams.TryGetValue(out CUE4Parse.UE4.Objects.Core.Math.FVector sTan, "StartTangent")) spDict["StartTangent"] = new[] { sTan.X, sTan.Y, sTan.Z };
                            if (spParams.TryGetValue(out CUE4Parse.UE4.Objects.Core.Math.FVector ePos, "EndPos")) spDict["EndPos"] = new[] { ePos.X, ePos.Y, ePos.Z };
                            if (spParams.TryGetValue(out CUE4Parse.UE4.Objects.Core.Math.FVector eTan, "EndTangent")) spDict["EndTangent"] = new[] { eTan.X, eTan.Y, eTan.Z };
                            if (spParams.TryGetValue(out CUE4Parse.UE4.Objects.Core.Math.FVector2D sScl, "StartScale")) spDict["StartScale"] = new[] { sScl.X, sScl.Y };
                            if (spParams.TryGetValue(out CUE4Parse.UE4.Objects.Core.Math.FVector2D eScl, "EndScale")) spDict["EndScale"] = new[] { eScl.X, eScl.Y };
                            if (spParams.TryGetValue(out float sRoll, "StartRoll")) spDict["StartRoll"] = sRoll;
                            if (spParams.TryGetValue(out float eRoll, "EndRoll")) spDict["EndRoll"] = eRoll;
                            if (spParams.TryGetValue(out CUE4Parse.UE4.Objects.Core.Math.FVector2D sOff, "StartOffset")) spDict["StartOffset"] = new[] { sOff.X, sOff.Y };
                            if (spParams.TryGetValue(out CUE4Parse.UE4.Objects.Core.Math.FVector2D eOff, "EndOffset")) spDict["EndOffset"] = new[] { eOff.X, eOff.Y };
                            entry["SplineParams"] = spDict;
                        }
                        if (spObj.TryGetValue(out CUE4Parse.UE4.Objects.UObject.FName fwdName, "ForwardAxis") && !fwdName.IsNone)
                            entry["ForwardAxis"] = fwdName.Text;
                        else
                        {
                            var fwdProp = spObj.Properties.FirstOrDefault(pt => pt.Name.Text == "ForwardAxis")?.Tag?.GenericValue?.ToString();
                            if (!string.IsNullOrWhiteSpace(fwdProp)) entry["ForwardAxis"] = fwdProp;
                        }
                        if (spObj.TryGetValue(out CUE4Parse.UE4.Objects.Core.Math.FVector upDir, "SplineUpDir"))
                            entry["SplineUpDir"] = new[] { upDir.X, upDir.Y, upDir.Z };
                        if (spObj.TryGetValue(out float bMin, "SplineBoundaryMin")) entry["SplineBoundaryMin"] = bMin;
                        if (spObj.TryGetValue(out float bMax, "SplineBoundaryMax")) entry["SplineBoundaryMax"] = bMax;
                        if (spObj.TryGetValue(out bool bSmooth, "bSmoothInterpRollScale")) entry["bSmoothInterpRollScale"] = bSmooth;
                    }
                    else
                    {
                        entry["Type"] = "StaticMesh";
                    }
                    entry["MeshPath"] = meshPathStr;
                    entry["MeshName"] = sm.Mesh.Name;
                    entry["IsHlod"] = sm.IsHlod;
                    entry["MeshJson"] = EnsureMeshExported(sm.Mesh);
                    entry["Materials"] = sm.Materials.Select(m => m is not null ? EnsureMaterialExported(m) : null).ToArray();
                    entry["InstanceCount"] = sm.InstanceLocalMatrices?.Count ?? 0;
                    if (sm.InstanceLocalMatrices is { Count: > 0 } instMats)
                    {
                        var instList = new List<object>(instMats.Count);
                        foreach (var instLocal in instMats)
                        {
                            var instWorld = instLocal * nodeWorld;
                            if (Matrix4x4.Decompose(instWorld, out var iScl, out var iRot, out var iTrans))
                            {
                                var iLocCm = new Vector3(iTrans.X, iTrans.Z, iTrans.Y) * 100f;
                                var iScale = new Vector3(iScl.X, iScl.Z, iScl.Y);
                                var iURot = UnrealSpace.ToUnrealQuat(Quaternion.Normalize(iRot)).Rotator();
                                instList.Add(new
                                {
                                    LocationCm = new[] { iLocCm.X, iLocCm.Y, iLocCm.Z },
                                    RotationDeg = new[] { iURot.Pitch, iURot.Yaw, iURot.Roll },
                                    Scale = new[] { iScale.X, iScale.Y, iScale.Z }
                                });
                            }
                        }
                        entry["Instances"] = instList;
                    }
                    break;
                case SceneSkeletalMesh ssm:
                {
                    var skmPathStr = ssm.Mesh.GetPathName();
                    entry["Type"] = "SkeletalMesh";
                    entry["MeshPath"] = skmPathStr;
                    entry["MeshName"] = ssm.Mesh.Name;
                    entry["IsHlod"] = ssm.IsHlod;
                    entry["MeshJson"] = EnsureSkeletalMeshExported(ssm.Mesh);
                    entry["Materials"] = ssm.Materials.Select(m => m is not null ? EnsureMaterialExported(m) : null).ToArray();
                    entry["InstanceCount"] = 0;
                    break;
                }
                case SceneNiagara sn:
                    entry["Type"] = "Niagara";
                    entry["NiagaraName"] = sn.Name;
                    if (sn.SourceObject is { } nObj)
                    {
                        var isCascadeComp = nObj.ExportType.Contains("ParticleSystem", StringComparison.OrdinalIgnoreCase);
                        var nSys = isCascadeComp
                            ? (nObj.TryGetValue(out CUE4Parse.UE4.Objects.UObject.FPackageIndex tmplIdx, "Template") && tmplIdx is { IsNull: false } && TryLoadCascadeObj(tmplIdx, out var tmplObj) && tmplObj is not null ? tmplObj : nObj)
                            : (NiagaraAsset.ResolveSystemAssetFromComponent(nObj) ?? nObj);
                        if (isCascadeComp && nSys.ExportType is not "ParticleSystem")
                        {
                            // Unresolved Cascade ParticleSystemComponent with no template: skip writing an empty niagara.json.
                            break;
                        }
                        var nKey = nSys.GetPathName();
                        if (!exportedNiagaras.TryGetValue(nKey, out var nJson))
                        {
                            var nDir = Path.Combine(niagaraDir, SanitizeName(nSys.Name));
                            Directory.CreateDirectory(nDir);
                            nJson = nSys.ExportType is "ParticleSystem"
                                ? WriteCascadeFiles(nSys, nDir, meshesDir, matsDir, exportedMeshes, exportedMaterials)
                                : WriteNiagaraFiles(nSys, nDir, meshesDir, matsDir, exportedMeshes, exportedMaterials);
                            exportedNiagaras[nKey] = nJson;
                        }
                        entry["NiagaraJson"] = nJson;
                    }
                    break;
                case LocalLightComponent ll:
                    entry["Type"] = ll.GetType().Name;
                    entry["Color"] = new[] { ll.Color.X, ll.Color.Y, ll.Color.Z };
                    entry["Intensity"] = ll.Intensity;
                    entry["IntensityUnits"] = ll.IntensityUnits.ToString();
                    entry["AttenuationRadius"] = ll.AttenuationRadius;
                    entry["UseInverseSquaredFalloff"] = ll.UseInverseSquaredFalloff;
                    if (ll is SceneSpotLight sp)
                    {
                        entry["InnerConeAngle"] = sp.InnerConeAngle;
                        entry["OuterConeAngle"] = sp.OuterConeAngle;
                    }
                    else if (ll is SceneRectLight rl)
                    {
                        entry["SourceWidth"] = rl.SourceWidth;
                        entry["SourceHeight"] = rl.SourceHeight;
                    }
                    ExportLightFunction(ll, entry);
                    break;
                case SceneDirectionalLight dl:
                    entry["Type"] = "DirectionalLight";
                    entry["Color"] = new[] { dl.Color.X, dl.Color.Y, dl.Color.Z };
                    entry["Intensity"] = dl.Intensity;
                    ExportLightFunction(dl, entry);
                    break;
                case SceneSkyLight sky:
                    entry["Type"] = "SkyLight";
                    entry["Color"] = new[] { sky.Color.X, sky.Color.Y, sky.Color.Z };
                    entry["Intensity"] = sky.Intensity;
                    break;
                case SceneDecal decal:
                    entry["Type"] = "Decal";
                    entry["DecalSize"] = new[] { decal.DecalSize.X, decal.DecalSize.Y, decal.DecalSize.Z };
                    entry["SortOrder"] = decal.SortOrder;
                    entry["FadeScreenSize"] = decal.FadeScreenSize;
                    if (decal.DecalMaterial is not null)
                        entry["DecalMaterialJson"] = EnsureMaterialExported(decal.DecalMaterial);
                    break;
                case SceneCapture cap:
                    entry["Type"] = cap.IsCube ? "SceneCaptureCube" : "SceneCapture2D";
                    entry["FOVAngle"] = cap.FovAngle;
                    entry["ProjectionType"] = cap.ProjectionType;
                    entry["OrthoWidth"] = cap.OrthoWidth;
                    entry["CaptureSource"] = cap.CaptureSource;
                    entry["PrimitiveRenderMode"] = cap.PrimitiveRenderMode;
                    entry["CompositeMode"] = cap.CompositeMode;
                    entry["bCaptureEveryFrame"] = cap.CaptureEveryFrame;
                    entry["bCaptureOnMovement"] = cap.CaptureOnMovement;
                    entry["bAlwaysPersistRenderingState"] = cap.AlwaysPersistRenderingState;
                    entry["bUseRayTracingIfEnabled"] = cap.UseRayTracingIfEnabled;
                    entry["bConsiderUnrenderedOpaquePixelAsFullyTranslucent"] = cap.ConsiderUnrenderedOpaquePixelAsFullyTranslucent;
                    entry["bUseShowOnlyList"] = cap.UseShowOnlyList;
                    entry["MaxViewDistanceOverride"] = cap.MaxViewDistanceOverride;
                    entry["CaptureSortPriority"] = cap.CaptureSortPriority;
                    entry["PostProcessBlendWeight"] = cap.PostProcessBlendWeight;
                    if (cap.CustomNearClippingPlane.HasValue)
                        entry["CustomNearClippingPlane"] = cap.CustomNearClippingPlane.Value;
                    entry["bUseCustomProjectionMatrix"] = cap.UseCustomProjectionMatrix;
                    entry["bEnableClipPlane"] = cap.EnableClipPlane;
                    entry["ClipPlaneBase"] = new[] { cap.ClipPlaneBase.X, cap.ClipPlaneBase.Y, cap.ClipPlaneBase.Z };
                    entry["ClipPlaneNormal"] = new[] { cap.ClipPlaneNormal.X, cap.ClipPlaneNormal.Y, cap.ClipPlaneNormal.Z };
                    if (cap.PostProcessSettings.Count > 0)
                        entry["PostProcessSettings"] = cap.PostProcessSettings;
                    if (cap.ShowFlagSettings.Count > 0)
                        entry["ShowFlagSettings"] = cap.ShowFlagSettings.Select(sf => new { sf.ShowFlagName, sf.Enabled }).ToArray();
                    if (cap.TextureTarget is { } rtObj)
                    {
                        var rtSafe = SanitizeName(rtObj.Name);
                        var rtDir = Path.Combine(sharedTexDir, rtSafe + "_rt");
                        entry["TextureTargetJson"] = WriteRenderTargetFiles(rtObj, rtDir, rtObj.Name);
                        entry["TextureTargetName"] = rtObj.Name;
                    }
                    break;
                case SceneCamera cam:
                    entry["Type"] = cam.IsCineCamera ? "CineCamera" : "Camera";
                    entry["FieldOfView"] = cam.FieldOfView;
                    entry["AspectRatio"] = cam.AspectRatio;
                    entry["bConstrainAspectRatio"] = cam.ConstrainAspectRatio;
                    entry["ProjectionMode"] = cam.ProjectionMode;
                    entry["OrthoWidth"] = cam.OrthoWidth;
                    entry["OrthoNearClipPlane"] = cam.OrthoNearClipPlane;
                    entry["OrthoFarClipPlane"] = cam.OrthoFarClipPlane;
                    entry["bUsePawnControlRotation"] = cam.UsePawnControlRotation;
                    entry["PostProcessBlendWeight"] = cam.PostProcessBlendWeight;
                    if (cam.PostProcessSettings.Count > 0)
                        entry["PostProcessSettings"] = cam.PostProcessSettings;
                    if (cam.IsCineCamera)
                    {
                        entry["SensorWidth"] = cam.SensorWidth;
                        entry["SensorHeight"] = cam.SensorHeight;
                        entry["SqueezeFactor"] = cam.SqueezeFactor;
                        entry["MinFocalLength"] = cam.MinFocalLength;
                        entry["MaxFocalLength"] = cam.MaxFocalLength;
                        entry["MinFStop"] = cam.MinFStop;
                        entry["MaxFStop"] = cam.MaxFStop;
                        entry["DiaphragmBladeCount"] = cam.DiaphragmBladeCount;
                        entry["CurrentFocalLength"] = cam.CurrentFocalLength;
                        entry["CurrentAperture"] = cam.CurrentAperture;
                        entry["FocusMethod"] = cam.FocusMethod;
                        entry["ManualFocusDistance"] = cam.ManualFocusDistance;
                        entry["FocusOffset"] = cam.FocusOffset;
                        entry["bSmoothFocusChanges"] = cam.SmoothFocusChanges;
                        entry["FocusSmoothingInterpSpeed"] = cam.FocusSmoothingInterpSpeed;
                    }
                    break;
                case SceneLandscape sl:
                    landscapeComponents.Add((sl, nodeWorld, wLoc, wRot, wScl));
                    break;
            }

            if (entry.ContainsKey("Type"))
            {
                if (node.SourceObject is { } srcActor)
                {
                    var rtGrid = UnrealSpace.GetInherited<CUE4Parse.UE4.Objects.UObject.FName>(srcActor, "RuntimeGrid", default);
                    if (!rtGrid.IsNone && !string.IsNullOrWhiteSpace(rtGrid.Text))
                        entry["RuntimeGrid"] = rtGrid.Text;
                    if (UnrealSpace.TryGetInherited(srcActor, "bIsSpatiallyLoaded", out bool bSpatiallyLoaded))
                        entry["IsSpatiallyLoaded"] = bSpatiallyLoaded;
                }
                actors.Add(entry);
            }

            foreach (var child in node.Children)
                Collect(child);
        }

        foreach (var root in scene.RootObjects)
            Collect(root);

        var landscapes = ExportLandscapeGroups(landscapeComponents, landscapesDir, EnsureMaterialExported, provider, log);
        var wpCells = scene.WorldPartitionCells.Select(c => new
        {
            c.Name,
            c.PackagePath,
            BoundsMinCm = new[] { c.BoundsMinCm.X, c.BoundsMinCm.Y, c.BoundsMinCm.Z },
            BoundsMaxCm = new[] { c.BoundsMaxCm.X, c.BoundsMaxCm.Y, c.BoundsMaxCm.Z },
            c.HierarchicalLevel,
            c.GridName,
            c.IsSpatiallyLoaded,
            c.IsHlod,
            c.IsLoaded
        }).ToList();

        var streamingLevels = scene.DiscoveredStreamingLevels.Select(s => new
        {
            s.Name,
            s.PackagePath,
            s.IsAlwaysLoaded,
            s.InitiallyLoaded,
            s.InitiallyVisible,
            s.StreamingClass,
            s.IsResolvable
        }).ToList();

        var worldPkgPath = ResolvePakPackagePath(provider, scene.Levels.FirstOrDefault()?.PackagePath, scene.WorldName);
        var worldPayload = new
        {
            WorldName = scene.WorldName,
            PackagePath = worldPkgPath,
            LevelCount = scene.Levels.Count,
            ActorCount = actors.Count,
            LandscapeCount = landscapes.Count,
            HeightFog = scene.HeightFog is { } hf ? new
            {
                hf.FogDensity,
                hf.FogHeightFalloff,
                hf.FogMaxOpacity,
                hf.StartDistance,
                InscatteringColor = new[] { hf.FogInscatteringColor.X, hf.FogInscatteringColor.Y, hf.FogInscatteringColor.Z }
            } : null,
            WorldPartition = new
            {
                IsPartitioned = wpCells.Count > 0,
                CellCount = wpCells.Count,
                Cells = wpCells
            },
            StreamingLevels = streamingLevels,
            Landscapes = landscapes,
            Actors = actors
        };

        File.WriteAllText(worldJsonPath, JsonSerializer.Serialize(worldPayload, _jsonOpts));
        var manifestPath = WriteManifestAndQueue("World", scene.WorldName, worldPkgPath, outDir, new Dictionary<string, string>
        {
            ["WorldJson"] = worldJsonPath
        });
        sw.Stop();
        var uniqueTexCount = sharedTexCache?.ByLookupKey.Count ?? 0;
        log?.Invoke($"[Export to Unreal] Exported World '{scene.WorldName}' ({actors.Count} actors, {exportedMeshes.Count} meshes, {exportedMaterials.Count} materials, {uniqueTexCount} unique textures, {landscapes.Count} landscapes, {wpCells.Count} WP cells) in {sw.Elapsed.TotalSeconds:F2}s -> {outDir}");
        return new ExportOutcome(true, "World", scene.WorldName, outDir, manifestPath, $"Exported World '{scene.WorldName}' ({actors.Count} actors, {landscapes.Count} landscapes, {wpCells.Count} WP cells) in {sw.Elapsed.TotalSeconds:F2}s");
    }

    private static List<object> ExportLandscapeGroups(
        List<(SceneLandscape Node, Matrix4x4 WorldMat, Vector3 LocCm, Vector3 RotDeg, Vector3 Scl)> items,
        string landscapesDir,
        Func<MaterialAsset, string> ensureMaterialExported,
        IFileProvider? provider,
        Action<string>? log)
    {
        var results = new List<object>();
        if (items.Count == 0)
            return results;

        var texCache = new Dictionary<string, (byte[] Bytes, int Width, int Height)?>(StringComparer.OrdinalIgnoreCase);

        (byte[] Bytes, int Width, int Height)? GetRawBgra8(UTexture2D? tex)
        {
            if (tex is null) return null;
            var key = tex.GetPathName();
            if (texCache.TryGetValue(key, out var cached)) return cached;

            try
            {
                var mip = tex.GetMip(0);
                var data = mip?.BulkData?.Data;
                var w = tex.PlatformData?.SizeX ?? 0;
                var h = tex.PlatformData?.SizeY ?? 0;
                if (data is null || w <= 0 || h <= 0 || tex.Format != EPixelFormat.PF_B8G8R8A8)
                {
                    texCache[key] = null;
                    return null;
                }

                if (tex.Owner?.Provider is { } prov && PixelFormatUtils.PixelFormats.TryGetValue(tex.Format, out var fmtInfo) && fmtInfo.Supported && fmtInfo.BlockBytes > 0)
                {
                    var platform = prov.Versions.Platform;
                    if (platform == ETexturePlatform.XboxAndPlaystation4)
                        data = PlatformDeswizzlers.DeswizzleXBPS4(data, mip!, fmtInfo);
                    else if (platform == ETexturePlatform.NintendoSwitch)
                        data = PlatformDeswizzlers.GetDeswizzledData(data, mip!, fmtInfo);
                    else if (platform == ETexturePlatform.Playstation5 && tex.CookPlatformTilingSettings is not ETextureCookPlatformTilingSettings.TCPTS_DoNotTile)
                        data = PlatformDeswizzlers.DeswizzlePS5(data, mip!, fmtInfo);
                }

                if (data.Length < w * h * 4)
                {
                    texCache[key] = null;
                    return null;
                }

                var tuple = (data, w, h);
                texCache[key] = tuple;
                return tuple;
            }
            catch (Exception e)
            {
                log?.Invoke($"[Export to Unreal] Landscape texture '{tex.Name}' read failed: {e.Message}");
                texCache[key] = null;
                return null;
            }
        }

        var valid = items
            .Where(x => x.Node.SourceComponent is { ComponentSizeQuads: > 0, SubsectionSizeQuads: > 0, NumSubsections: > 0 })
            .ToList();

        var groups = valid.GroupBy(x =>
        {
            var ownerKey = x.Node.Parent?.Path ?? x.Node.SourceComponent.Outer?.GetPathName() ?? "Landscape";
            return (ownerKey, x.Node.SourceComponent.NumSubsections, x.Node.SourceComponent.SubsectionSizeQuads);
        });

        int groupIdx = 0;
        foreach (var grp in groups)
        {
            var comps = grp.ToList();
            int minX = int.MaxValue, minY = int.MaxValue, maxX = int.MinValue, maxY = int.MinValue;
            foreach (var c in comps)
                c.Node.SourceComponent.GetComponentExtent(ref minX, ref minY, ref maxX, ref maxY);

            int width = maxX - minX + 1;
            int height = maxY - minY + 1;
            if (width <= 1 || height <= 1 || (long)width * height > 8192L * 8192L)
            {
                log?.Invoke($"[Export to Unreal] Skipping landscape group '{grp.Key.ownerKey}': invalid dimensions {width}x{height}");
                continue;
            }

            var heightData = new ushort[width * height];
            Array.Fill(heightData, (ushort)32768);
            var weightLayers = new Dictionary<string, (byte[] Data, float[] DebugColor, string? LayerInfoPkg)>(StringComparer.OrdinalIgnoreCase);

            int numSub = grp.Key.NumSubsections;
            int subQuads = grp.Key.SubsectionSizeQuads;
            int subVerts = subQuads + 1;
            int sampledCount = 0;

            foreach (var item in comps)
            {
                var comp = item.Node.SourceComponent;
                var hTex = GetRawBgra8(comp.GetHeightmap());
                if (hTex is null) continue;
                sampledCount++;

                var (hBytes, hW, hH) = hTex.Value;
                int compVerts = comp.ComponentSizeQuads + 1;
                int hOffX = (int)Math.Round(hW * comp.HeightmapScaleBias.Z);
                int hOffY = (int)Math.Round(hH * comp.HeightmapScaleBias.W);

                for (int ly = 0; ly < compVerts; ly++)
                {
                    int subNumY = ly > 0 ? (ly - 1) / subQuads : 0;
                    int subY = ly > 0 ? ((ly - 1) % subQuads) + 1 : 0;
                    int ty = subNumY * subVerts + subY + hOffY;
                    int gy = comp.SectionBaseY + ly - minY;
                    if ((uint)ty >= (uint)hH || (uint)gy >= (uint)height) continue;

                    for (int lx = 0; lx < compVerts; lx++)
                    {
                        int subNumX = lx > 0 ? (lx - 1) / subQuads : 0;
                        int subX = lx > 0 ? ((lx - 1) % subQuads) + 1 : 0;
                        int tx = subNumX * subVerts + subX + hOffX;
                        int gx = comp.SectionBaseX + lx - minX;
                        if ((uint)tx >= (uint)hW || (uint)gx >= (uint)width) continue;

                        int p = (ty * hW + tx) * 4;
                        heightData[gy * width + gx] = (ushort)((hBytes[p + 2] << 8) | hBytes[p + 1]);
                    }
                }

                var wTextures = comp.GetWeightmapTextures();
                var allocs = comp.GetWeightmapLayerAllocations();
                if (wTextures.Length > 0 && allocs.Length > 0)
                {
                    foreach (var alloc in allocs)
                    {
                        if (alloc.WeightmapTextureIndex >= wTextures.Length || alloc.WeightmapTextureChannel > 3)
                            continue;
                        var wTex = GetRawBgra8(wTextures[alloc.WeightmapTextureIndex]);
                        if (wTex is null) continue;

                        string layerName = alloc.GetLayerName();
                        float[] debugColor = [0.35f, 0.55f, 0.25f, 1f];
                        string? layerInfoPkg = null;
                        if (alloc.LayerInfo is { IsNull: false } &&
                            alloc.LayerInfo.TryLoad<ULandscapeLayerInfoObject>(out var liObj) && liObj is not null)
                        {
                            if (!liObj.LayerName.IsNone && !string.IsNullOrWhiteSpace(liObj.LayerName.Text))
                                layerName = liObj.LayerName.Text;
                            var dc = liObj.LayerUsageDebugColor;
                            debugColor = [dc.R, dc.G, dc.B, dc.A];
                            layerInfoPkg = ResolvePakPackagePath(provider, liObj.GetPathName(), liObj.Name);
                        }
                        if (string.IsNullOrWhiteSpace(layerName) || layerName.Equals("None", StringComparison.OrdinalIgnoreCase))
                            continue;
                        if (layerName.Equals(LandscapeSystem.VisibilityLayer, StringComparison.OrdinalIgnoreCase))
                            continue;

                        if (!weightLayers.TryGetValue(layerName, out var layerEntry))
                        {
                            layerEntry = (new byte[width * height], debugColor, layerInfoPkg);
                            weightLayers[layerName] = layerEntry;
                        }

                        var (wBytes, wW, wH) = wTex.Value;
                        int wOffX = (int)Math.Round(wW * comp.WeightmapScaleBias.Z);
                        int wOffY = (int)Math.Round(wH * comp.WeightmapScaleBias.W);
                        // FColor byte order: B=0, G=1, R=2, A=3
                        int chOffset = alloc.WeightmapTextureChannel switch
                        {
                            0 => 2,
                            1 => 1,
                            2 => 0,
                            _ => 3
                        };

                        for (int ly = 0; ly < compVerts; ly++)
                        {
                            int subNumY = ly > 0 ? (ly - 1) / subQuads : 0;
                            int subY = ly > 0 ? ((ly - 1) % subQuads) + 1 : 0;
                            int ty = subNumY * subVerts + subY + wOffY;
                            int gy = comp.SectionBaseY + ly - minY;
                            if ((uint)ty >= (uint)wH || (uint)gy >= (uint)height) continue;

                            for (int lx = 0; lx < compVerts; lx++)
                            {
                                int subNumX = lx > 0 ? (lx - 1) / subQuads : 0;
                                int subX = lx > 0 ? ((lx - 1) % subQuads) + 1 : 0;
                                int tx = subNumX * subVerts + subX + wOffX;
                                int gx = comp.SectionBaseX + lx - minX;
                                if ((uint)tx >= (uint)wW || (uint)gx >= (uint)width) continue;

                                layerEntry.Data[gy * width + gx] = wBytes[(ty * wW + tx) * 4 + chOffset];
                            }
                        }
                    }
                }
            }

            if (sampledCount == 0)
            {
                log?.Invoke($"[Export to Unreal] Skipping landscape group '{grp.Key.ownerKey}': no readable PF_B8G8R8A8 heightmaps");
                continue;
            }

            var first = comps[0];
            // Walk up Parent chain past RootComponent0 (USceneComponent) to reach the actual ALandscape actor!
            SceneObject? ownerNode = first.Node.Parent;
            while (ownerNode is not null &&
                   !ownerNode.ClassName.Contains("Landscape", StringComparison.OrdinalIgnoreCase) &&
                   ownerNode.Parent is not null)
            {
                ownerNode = ownerNode.Parent;
            }
            UObject? landscapeObj = (ownerNode?.SourceObject is not null &&
                                     ownerNode.ClassName.Contains("Landscape", StringComparison.OrdinalIgnoreCase))
                ? ownerNode.SourceObject
                : first.Node.SourceComponent.Outer?.Load();
            var rawName = (ownerNode is not null && ownerNode.ClassName.Contains("Landscape", StringComparison.OrdinalIgnoreCase))
                ? ownerNode.Name
                : (landscapeObj?.Name ?? ownerNode?.Name ?? $"Landscape_{groupIdx}");
            var safeLandName = SanitizeName($"{rawName}_{groupIdx}");
            groupIdx++;

            // Resolve true ALandscape / ALandscapeStreamingProxy transform from its RootComponent!
            // WorldLoader only calls ApplyTransform on RootComponent0 (leaving actorNode.WorldMatrix = Identity with Scale=[1,1,1]!).
            Vector3 locCm = Vector3.Zero;
            Vector3 rotDeg = Vector3.Zero;
            Vector3 scl = new Vector3(100f, 100f, 100f);
            bool bGotRootXform = false;
            SceneObject? rootCompNode = ownerNode?.Children.FirstOrDefault(c =>
                c.Name.Equals("RootComponent0", StringComparison.OrdinalIgnoreCase) ||
                c.Name.Equals("RootComponent", StringComparison.OrdinalIgnoreCase));
            if (rootCompNode is not null && Matrix4x4.Decompose(rootCompNode.WorldMatrix, out var rS, out var rR, out var rT))
            {
                locCm = new Vector3(rT.X, rT.Z, rT.Y) * 100f;
                scl = new Vector3(rS.X, rS.Z, rS.Y);
                var rUR = UnrealSpace.ToUnrealQuat(Quaternion.Normalize(rR)).Rotator();
                rotDeg = new Vector3(rUR.Pitch, rUR.Yaw, rUR.Roll);
                bGotRootXform = true;
            }
            else if (landscapeObj is not null &&
                     UnrealSpace.TryGetInherited(landscapeObj, "RootComponent", out CUE4Parse.UE4.Objects.UObject.FPackageIndex? rcIdx) &&
                     UnrealSpace.Load(rcIdx) is { } rcObj)
            {
                var rl = UnrealSpace.GetInherited(rcObj, "RelativeLocation", CUE4Parse.UE4.Objects.Core.Math.FVector.ZeroVector);
                var rr = UnrealSpace.GetInherited(rcObj, "RelativeRotation", CUE4Parse.UE4.Objects.Core.Math.FRotator.ZeroRotator);
                var rs = UnrealSpace.GetInherited(rcObj, "RelativeScale3D", new CUE4Parse.UE4.Objects.Core.Math.FVector(100f, 100f, 100f));
                locCm = new Vector3(rl.X, rl.Y, rl.Z);
                rotDeg = new Vector3(rr.Pitch, rr.Yaw, rr.Roll);
                scl = new Vector3(rs.X, rs.Y, rs.Z);
                bGotRootXform = true;
            }
            if (!bGotRootXform)
            {
                locCm = first.LocCm;
                rotDeg = first.RotDeg;
                scl = first.Scl;
                var fc = first.Node.SourceComponent;
                locCm -= new Vector3(fc.SectionBaseX * scl.X, fc.SectionBaseY * scl.Y, 0f);
            }
            // In cooked streaming proxies (e.g. Apollo_Terrain_LS_A1), RootComponent0 sits at (-130048 + SectionOffset*Scale),
            // whereas ALandscape::Import(Guid, MinX, MinY, MaxX, MaxY, ...) places component (MinX, MinY) at ActorLoc + (MinX, MinY, 0)*Scale.
            // Subtract (MinX, MinY, 0) in actor-local space (rotated + scaled) so every tile aligns to 0.000mm!
            if (bGotRootXform)
            {
                var qRoot = new CUE4Parse.UE4.Objects.Core.Math.FRotator(rotDeg.X, rotDeg.Y, rotDeg.Z).Quaternion();
                var localOff = new Vector3(minX * scl.X, minY * scl.Y, 0f);
                var uq = new Quaternion(qRoot.X, qRoot.Y, qRoot.Z, qRoot.W);
                locCm -= Vector3.Transform(localOff, uq);
            }

            // Collect RuntimeVirtualTextures metadata assigned to this ALandscape / ALandscapeStreamingProxy
            var rvtList = new List<object>();
            string? rvtPassType = null;
            if (landscapeObj is not null)
            {
                var passProp = landscapeObj.Properties.FirstOrDefault(pt => pt.Name.Text == "VirtualTextureRenderPassType")?.Tag?.GenericValue?.ToString();
                if (!string.IsNullOrWhiteSpace(passProp)) rvtPassType = passProp;
                if (UnrealSpace.TryGetInherited(landscapeObj, "RuntimeVirtualTextures", out CUE4Parse.UE4.Objects.UObject.FPackageIndex[]? rvtArr) && rvtArr is { Length: > 0 })
                {
                    foreach (var rvtIdx in rvtArr)
                    {
                        if (rvtIdx is not { IsNull: false } || !rvtIdx.TryLoad<UObject>(out var rvtObj) || rvtObj is null) continue;
                        var mtStr = rvtObj.Properties.FirstOrDefault(pt => pt.Name.Text == "MaterialType")?.Tag?.GenericValue?.ToString() ?? "BaseColor_Normal_Specular";
                        rvtList.Add(new
                        {
                            Name = rvtObj.Name,
                            PackagePath = ResolvePakPackagePath(provider, rvtObj.GetPathName(), rvtObj.Name),
                            MaterialType = mtStr,
                            TileCount = rvtObj.GetOrDefault("TileCount", 8),
                            TileSize = rvtObj.GetOrDefault("TileSize", 2),
                            TileBorderSize = rvtObj.GetOrDefault("TileBorderSize", 2),
                            bCompressTextures = rvtObj.GetOrDefault("bCompressTextures", true),
                            bClearTextures = rvtObj.GetOrDefault("bClearTextures", true),
                            bSinglePhysicalSpace = rvtObj.GetOrDefault("bSinglePhysicalSpace", true),
                            bAdaptive = rvtObj.GetOrDefault("bAdaptive", false)
                        });
                    }
                }
            }

            string? matJson = null;
            UUnrealMaterial? resolvedLandMat = null;
            if (landscapeObj is not null)
            {
                if (UnrealSpace.TryGetInherited(landscapeObj, "LandscapeMaterial", out CUE4Parse.UE4.Objects.UObject.FPackageIndex? lmIdx) &&
                    lmIdx?.TryLoad<UUnrealMaterial>(out var lmMat) == true && lmMat is not null)
                {
                    resolvedLandMat = lmMat;
                }
                else if (UnrealSpace.TryGetInherited(landscapeObj, "LandscapeMaterialOverride", out CUE4Parse.UE4.Objects.UObject.FPackageIndex? lmoIdx) &&
                         lmoIdx?.TryLoad<UUnrealMaterial>(out var lmoMat) == true && lmoMat is not null)
                {
                    resolvedLandMat = lmoMat;
                }
            }
            if (resolvedLandMat is null && first.Node.SourceComponent.OverrideMaterial is { IsNull: false } omIdx &&
                omIdx.TryLoad<UUnrealMaterial>(out var omMat) && omMat is not null)
            {
                resolvedLandMat = omMat;
            }
            if (resolvedLandMat is null &&
                UnrealSpace.TryGetInherited(first.Node.SourceComponent, "MaterialInstances", out CUE4Parse.UE4.Objects.UObject.FPackageIndex[]? miArr) &&
                miArr is { Length: > 0 })
            {
                foreach (var miIdx in miArr)
                {
                    if (miIdx is { IsNull: false } && miIdx.TryLoad<UUnrealMaterial>(out var miMat) && miMat is not null)
                    {
                        resolvedLandMat = miMat;
                        break;
                    }
                }
            }
            if (resolvedLandMat is not null)
                matJson = ensureMaterialExported(new MaterialAsset(resolvedLandMat));
            else if (first.Node.Material is not null)
                matJson = ensureMaterialExported(first.Node.Material);

            var binPath = Path.Combine(landscapesDir, $"{safeLandName}.bin");
            using (var fs = File.Create(binPath))
            using (var bw = new BinaryWriter(fs, Encoding.UTF8))
            {
                bw.Write(0x31444E4Cu); // "LND1"
                bw.Write(minX);
                bw.Write(minY);
                bw.Write(maxX);
                bw.Write(maxY);
                bw.Write(numSub);
                bw.Write(subQuads);
                bw.Write(width);
                bw.Write(height);
                bw.Write(weightLayers.Count);

                var hBuf = new byte[heightData.Length * 2];
                Buffer.BlockCopy(heightData, 0, hBuf, 0, hBuf.Length);
                bw.Write(hBuf);

                foreach (var (layerName, info) in weightLayers)
                {
                    var nameBytes = Encoding.UTF8.GetBytes(layerName);
                    bw.Write(nameBytes.Length);
                    bw.Write(nameBytes);
                    bw.Write(info.DebugColor[0]);
                    bw.Write(info.DebugColor[1]);
                    bw.Write(info.DebugColor[2]);
                    bw.Write(info.DebugColor[3]);
                    bw.Write(info.Data);
                }
            }

            results.Add(new
            {
                Name = safeLandName,
                LandscapeBin = binPath,
                LandscapeMaterialJson = matJson,
                PackagePath = ResolvePakPackagePath(provider, ownerNode?.Path ?? first.Node.Path, safeLandName),
                LocationCm = new[] { locCm.X, locCm.Y, locCm.Z },
                RotationDeg = new[] { rotDeg.X, rotDeg.Y, rotDeg.Z },
                Scale = new[] { scl.X, scl.Y, scl.Z },
                MinX = minX,
                MinY = minY,
                MaxX = maxX,
                MaxY = maxY,
                NumSubsections = numSub,
                SubsectionSizeQuads = subQuads,
                Width = width,
                Height = height,
                ComponentCount = sampledCount,
                LayerCount = weightLayers.Count,
                VirtualTextureRenderPassType = rvtPassType,
                RuntimeVirtualTextures = rvtList,
                Layers = weightLayers.Select(kv => new
                {
                    Name = kv.Key,
                    DebugColor = kv.Value.DebugColor,
                    LayerInfoPackagePath = kv.Value.LayerInfoPkg
                }).ToList()
            });
            log?.Invoke($"[Export to Unreal] Exported Landscape '{safeLandName}' ({width}x{height}, {sampledCount} comps, {weightLayers.Count} layers) -> {binPath}");
        }

        return results;
    }

    private static ExportOutcome ExportWorld(UWorld world, IFileProvider provider, Action<string>? log)
    {
        var tempScene = new WorldScene();
        WorldLoader.LoadWorld(world, tempScene, provider, log);
        return ExportLoadedScene(tempScene, log, provider);
    }

    private static ExportOutcome ExportStaticMesh(UStaticMesh mesh, Action<string>? log)
    {
        var safeName = SanitizeName(mesh.Name);
        var outDir = PrepareExportDir("StaticMesh", safeName);
        var matsDir = Path.Combine(outDir, "Materials");
        Directory.CreateDirectory(matsDir);
        var exportedMats = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var meshJsonPath = WriteStaticMeshFiles(mesh, outDir, matsDir, exportedMats);
        var objPath = Path.Combine(outDir, $"{safeName}.obj");

        var manifestPath = WriteManifestAndQueue("StaticMesh", mesh.Name, GetPakPackagePath(mesh), outDir, new Dictionary<string, string>
        {
            ["ObjFile"] = objPath,
            ["MeshJson"] = meshJsonPath
        });
        log?.Invoke($"[Export to Unreal] Exported StaticMesh '{mesh.Name}' ({exportedMats.Count} materials + textures) -> {outDir}");
        return new ExportOutcome(true, "StaticMesh", mesh.Name, outDir, manifestPath, $"Exported StaticMesh '{mesh.Name}'");
    }

    private static string WriteStaticMeshFiles(UStaticMesh mesh, string outDir, string matsDir, Dictionary<string, string> exportedMaterials)
    {
        var safeName = SanitizeName(mesh.Name);
        var objPath = Path.Combine(outDir, $"{safeName}.obj");
        var meshJsonPath = Path.Combine(outDir, "mesh.json");

        var vCount = 0;
        var iCount = 0;
        string? attribsPath = null;
        try
        {
            using var dto = new StaticMeshDto(mesh, ExplorerBridge.ToExportOptions());
            if (dto.LODs.Count > 0)
            {
                var lod = dto.LODs[0];
                WriteLodToObj(lod, objPath);
                vCount = lod.Vertices.Length;
                iCount = lod.Indices.Length;

                // Extract extra UV channels (UV1+, e.g. BaseSimple_4Layers layer index in UV1.x) & VertexColors
                var extraUvs = new List<float[]>();
                var rawLod = mesh.RenderData?.LODs is { Length: > 0 } ? mesh.RenderData.LODs[0] : null;
                if (rawLod?.VertexBuffer?.UV is { Length: > 0 } rawUvs && rawUvs.Length == vCount && rawUvs[0].UV is { Length: > 1 } firstUvSet)
                {
                    for (var c = 1; c < firstUvSet.Length; c++)
                    {
                        var ch = new float[vCount * 2];
                        for (var v = 0; v < vCount; v++)
                        {
                            var uvArr = rawUvs[v].UV;
                            if (c < uvArr.Length) { ch[v * 2] = uvArr[c].U; ch[v * 2 + 1] = uvArr[c].V; }
                        }
                        extraUvs.Add(ch);
                    }
                }
                else
                {
                    foreach (var extra in lod.ExtraUvs ?? [])
                    {
                        if (extra is null || extra.Length != vCount) continue;
                        var ch = new float[vCount * 2];
                        for (var v = 0; v < vCount; v++) { ch[v * 2] = extra[v].U; ch[v * 2 + 1] = extra[v].V; }
                        extraUvs.Add(ch);
                    }
                }

                byte[]? vColors = null;
                if (lod.VertexColors is { Length: > 0 } vcSets && vcSets[0].Colors is { } srcColors && srcColors.Length == vCount)
                {
                    vColors = new byte[vCount * 4];
                    for (var v = 0; v < vCount; v++)
                    {
                        vColors[v * 4 + 0] = srcColors[v].R;
                        vColors[v * 4 + 1] = srcColors[v].G;
                        vColors[v * 4 + 2] = srcColors[v].B;
                        vColors[v * 4 + 3] = srcColors[v].A;
                    }
                }

                if (extraUvs.Count > 0 || vColors is not null)
                {
                    attribsPath = Path.Combine(outDir, "mesh_attribs.bin");
                    using var bw = new BinaryWriter(File.Create(attribsPath));
                    bw.Write(0x4D415452u); // 'MATR'
                    bw.Write(vCount);
                    bw.Write(extraUvs.Count);
                    bw.Write(vColors is not null ? 1 : 0);
                    bw.Write(iCount);
                    foreach (var ch in extraUvs)
                        foreach (var f in ch)
                            bw.Write(f);
                    if (vColors is not null)
                        bw.Write(vColors);
                    foreach (var idx in lod.Sections.OrderBy(s => s.MaterialIndex)
                        .SelectMany(sec =>
                        {
                            var first = sec.FirstIndex;
                            var count = Math.Min(sec.NumFaces * 3, Math.Max(0, lod.Indices.Length - first));
                            var seg = new uint[count - (count % 3)];
                            if (seg.Length > 0) Array.Copy(lod.Indices, first, seg, 0, seg.Length);
                            return seg;
                        }))
                        bw.Write(idx);
                }
            }
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"[WriteStaticMeshFiles] Failed to export mesh geometry for '{mesh.Name}': {ex.Message}");
        }

        var slotMaterials = new List<object>();
        for (var i = 0; i < (mesh.Materials?.Length ?? 0); i++)
        {
            var mIdx = mesh.Materials![i];
            if (mIdx is not { IsNull: false } || !mIdx.TryLoad<UUnrealMaterial>(out var uMat) || uMat is null)
                continue;
            var matAsset = new MaterialAsset(uMat);
            var key = uMat.GetPathName();
            if (!exportedMaterials.TryGetValue(key, out var matJson))
            {
                (matJson, _) = GetOrExportMaterialFiles(matAsset, matsDir);
                exportedMaterials[key] = matJson;
            }
            slotMaterials.Add(new
            {
                SlotIndex = i,
                Name = GetUniqueMaterialExportName(matAsset),
                PackagePath = GetPakPackagePath(uMat, key),
                IsInstance = uMat is UMaterialInstance,
                IsMaterialInstanceDynamic = uMat is UMaterialInstanceDynamic,
                MaterialJson = matJson
            });
        }

        var hasNanite = mesh.RenderData?.NaniteResources is not null;
        if (hasNanite && vCount == 0)
        {
            Console.Error.WriteLine($"[WriteStaticMeshFiles] Nanite mesh '{mesh.Name}' has empty fallback LOD0; exporting metadata only.");
        }
        var collision = BuildStaticMeshCollision(mesh);
        var meshPayload = new
        {
            Name = mesh.Name,
            PackagePath = GetPakPackagePath(mesh),
            ObjFile = File.Exists(objPath) ? objPath : "",
            AttribsFile = attribsPath,
            VertexCount = vCount,
            IndexCount = iCount,
            HasNanite = hasNanite,
            Materials = slotMaterials,
            Collision = collision
        };
        File.WriteAllText(meshJsonPath, JsonSerializer.Serialize(meshPayload, _jsonOpts));
        return meshJsonPath;
    }

    /// <summary>
    /// Serializes the cooked BodySetup simple collision (AggGeom) and collision settings so the UE importer can rebuild
    /// the exact same UCX/USP/Sphere/Box/Capsule shapes instead of falling back to auto-generated box collision.
    /// Returns null when the mesh has no BodySetup or no simple collision and no custom settings worth carrying over.
    /// </summary>
    private static object? BuildStaticMeshCollision(UStaticMesh mesh)
    {
        try
        {
            if (mesh.BodySetup is not { IsNull: false } || !mesh.BodySetup.TryLoad(out var bodyObj) || bodyObj is null)
                return null;

            var props = bodyObj.Properties;
            var aggGeom = bodyObj.GetOrDefault<FKAggregateGeom?>("AggGeom");

            var boxes = new List<object>();
            var spheres = new List<object>();
            var capsules = new List<object>();
            var convex = new List<object>();
            var tapered = new List<object>();

            void AddShapeCommon(Dictionary<string, object?> d, FKShapeElem shape)
            {
                d["Name"] = shape.Name.IsNone ? null : shape.Name.Text;
                d["RestOffset"] = shape.RestOffset;
                d["bContributeToMass"] = shape.bContributeToMass;
                d["CollisionEnabled"] = (int)shape.CollisionEnabled;
            }

            if (aggGeom?.BoxElems is { } boxElems)
            {
                foreach (var e in boxElems)
                {
                    var d = new Dictionary<string, object?>();
                    AddShapeCommon(d, e);
                    d["Center"] = new[] { e.Center.X, e.Center.Y, e.Center.Z };
                    d["Rotation"] = new[] { e.Rotation.Pitch, e.Rotation.Yaw, e.Rotation.Roll };
                    d["X"] = e.X;
                    d["Y"] = e.Y;
                    d["Z"] = e.Z;
                    boxes.Add(d);
                }
            }
            if (aggGeom?.SphereElems is { } sphereElems)
            {
                foreach (var e in sphereElems)
                {
                    var d = new Dictionary<string, object?>();
                    AddShapeCommon(d, e);
                    d["Center"] = new[] { e.Center.X, e.Center.Y, e.Center.Z };
                    d["Radius"] = e.Radius;
                    spheres.Add(d);
                }
            }
            if (aggGeom?.SphylElems is { } sphylElems)
            {
                foreach (var e in sphylElems)
                {
                    var d = new Dictionary<string, object?>();
                    AddShapeCommon(d, e);
                    d["Center"] = new[] { e.Center.X, e.Center.Y, e.Center.Z };
                    d["Rotation"] = new[] { e.Rotation.Pitch, e.Rotation.Yaw, e.Rotation.Roll };
                    d["Radius"] = e.Radius;
                    d["Length"] = e.Length;
                    capsules.Add(d);
                }
            }
            if (aggGeom?.TaperedCapsuleElems is { } taperedElems)
            {
                foreach (var e in taperedElems)
                {
                    var d = new Dictionary<string, object?>();
                    AddShapeCommon(d, e);
                    d["Center"] = new[] { e.Center.X, e.Center.Y, e.Center.Z };
                    d["Rotation"] = new[] { e.Rotation.Pitch, e.Rotation.Yaw, e.Rotation.Roll };
                    d["Radius0"] = e.Radius0;
                    d["Radius1"] = e.Radius1;
                    d["Length"] = e.Length;
                    tapered.Add(d);
                }
            }
            if (aggGeom?.ConvexElems is { } convexElems)
            {
                foreach (var e in convexElems)
                {
                    var d = new Dictionary<string, object?>();
                    AddShapeCommon(d, e);
                    var verts = new List<float>(e.VertexData.Length * 3);
                    foreach (var v in e.VertexData)
                    {
                        verts.Add(v.X);
                        verts.Add(v.Y);
                        verts.Add(v.Z);
                    }
                    d["VertexData"] = verts;
                    d["IndexData"] = e.IndexData;
                    d["ElemBox"] = new[]
                    {
                        e.ElemBox.Min.X, e.ElemBox.Min.Y, e.ElemBox.Min.Z,
                        e.ElemBox.Max.X, e.ElemBox.Max.Y, e.ElemBox.Max.Z
                    };
                    d["Transform"] = new
                    {
                        Location = new[] { e.Transform.Translation.X, e.Transform.Translation.Y, e.Transform.Translation.Z },
                        Rotation = new[] { e.Transform.Rotation.X, e.Transform.Rotation.Y, e.Transform.Rotation.Z, e.Transform.Rotation.W },
                        Scale3D = new[] { e.Transform.Scale3D.X, e.Transform.Scale3D.Y, e.Transform.Scale3D.Z }
                    };
                    convex.Add(d);
                }
            }

            // Collision trace flag / response / flags live on UBodySetupCore / UBodySetup. Reading them generically
            // from the tag keeps enum-name or byte storage both working across UE versions.
            static int? ReadTagInt(IPropertyHolder holder, string name)
            {
                foreach (var p in holder.Properties)
                {
                    if (!string.Equals(p.Name.Text, name, StringComparison.OrdinalIgnoreCase)) continue;
                    var gv = p.Tag?.GenericValue;
                    if (gv is int iv) return iv;
                    if (gv is byte bv) return bv;
                    if (gv is long lv) return (int)lv;
                    if (gv is short sv) return sv;
                    if (gv is FName fn) return ParseEnumInt(fn.Text);
                    if (gv is EnumProperty ep) return ParseEnumInt(ep.Value.Text);
                }
                return null;
            }

            static int? ParseEnumInt(string? s)
            {
                if (string.IsNullOrWhiteSpace(s)) return null;
                var tail = s.Contains("::") ? s[(s.LastIndexOf("::", StringComparison.Ordinal) + 2)..] : s;
                if (int.TryParse(tail, out var iv)) return iv;
                // Named ECollisionTraceFlag fallback
                return tail switch
                {
                    "CTF_UseDefault" => 0,
                    "CTF_UseSimpleAndComplex" => 1,
                    "CTF_UseSimpleAsComplex" => 2,
                    "CTF_UseComplexAsSimple" => 3,
                    _ => null
                };
            }

            static bool? ReadTagBool(IPropertyHolder holder, string name)
            {
                foreach (var p in holder.Properties)
                {
                    if (!string.Equals(p.Name.Text, name, StringComparison.OrdinalIgnoreCase)) continue;
                    var gv = p.Tag?.GenericValue;
                    if (gv is bool b) return b;
                    if (gv is byte by) return by != 0;
                    if (gv is int ip) return ip != 0;
                }
                return null;
            }

            // DefaultInstance (FBodyInstance) carries the collision profile/collision enabled/object type.
            string? collisionProfile = null;
            int? collisionEnabled = null;
            int? objectType = null;
            bool? simulatePhysics = null;
            bool? doubleSided = null;
            try
            {
                var defInst = bodyObj.GetOrDefault<FBodyInstance?>("DefaultInstance");
                if (defInst is { } di)
                {
                    collisionEnabled = (int)di.CollisionEnabled;
                    objectType = (int)di.ObjectType;
                    simulatePhysics = di.bSimulatePhysics;
                }
                // Collision profile is stored as an FName inside the FBodyInstance struct; read it from the raw property.
                foreach (var p in props)
                {
                    if (!string.Equals(p.Name.Text, "DefaultInstance", StringComparison.OrdinalIgnoreCase)) continue;
                    if (p.Tag?.GenericValue is FScriptStruct { StructType: FStructFallback fb })
                    {
                        foreach (var ip in fb.Properties)
                        {
                            if (string.Equals(ip.Name.Text, "CollisionProfileName", StringComparison.OrdinalIgnoreCase))
                            {
                                var gv = ip.Tag?.GenericValue;
                                if (gv is FName fn) collisionProfile = fn.Text;
                                else if (gv is string str) collisionProfile = str;
                            }
                        }
                    }
                }
            }
            catch { /* DefaultInstance is optional */ }

            doubleSided = ReadTagBool(bodyObj, "bDoubleSidedGeometry");

            var traceFlag = ReadTagInt(bodyObj, "CollisionTraceFlag");
            if (traceFlag == 0) traceFlag = null; // CTF_UseDefault is the engine default

            var hasAny = boxes.Count + spheres.Count + capsules.Count + convex.Count + tapered.Count > 0;
            if (!hasAny && traceFlag is null && doubleSided is not true && collisionEnabled is null)
                return null;

            return new
            {
                CollisionTraceFlag = traceFlag,
                CollisionProfileName = string.IsNullOrWhiteSpace(collisionProfile) || collisionProfile == "None" ? null : collisionProfile,
                CollisionEnabled = collisionEnabled,
                ObjectType = objectType,
                SimulatePhysics = simulatePhysics,
                DoubleSidedGeometry = doubleSided,
                Boxes = boxes,
                Spheres = spheres,
                Capsules = capsules,
                Convex = convex,
                TaperedCapsules = tapered
            };
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"[WriteStaticMeshFiles] Failed to export collision for '{mesh.Name}': {ex.Message}");
            return null;
        }
    }

    private static ExportOutcome ExportSkeletalMesh(USkeletalMesh mesh, Action<string>? log)
    {
        var safeName = SanitizeName(mesh.Name);
        var outDir = PrepareExportDir("SkeletalMesh", safeName);
        var (meshJsonPath, wroteBin, boneCount, vertexCount, indexCount, materialCount) = WriteSkeletalMeshFiles(mesh, outDir);
        var binPath = Path.Combine(outDir, "skelmesh.bin");

        var manifestPath = WriteManifestAndQueue("SkeletalMesh", mesh.Name, GetPakPackagePath(mesh), outDir, new Dictionary<string, string>
        {
            ["MeshJson"] = meshJsonPath,
            ["SkelMeshBin"] = wroteBin ? binPath : ""
        });
        log?.Invoke($"[Export to Unreal] Exported SkeletalMesh '{mesh.Name}' (bones={boneCount}, verts={vertexCount}, tris={indexCount / 3}, mats={materialCount}) -> {outDir}");
        return new ExportOutcome(true, "SkeletalMesh", mesh.Name, outDir, manifestPath, $"Exported SkeletalMesh '{mesh.Name}'");
    }

    private static (string MeshJsonPath, bool WroteBin, int BoneCount, int VertexCount, int IndexCount, int MaterialCount) WriteSkeletalMeshFiles(
        USkeletalMesh mesh,
        string outDir,
        Func<MaterialAsset, (string MatJsonPath, string MatT3dPath)>? ensureMaterialExported = null)
    {
        var meshJsonPath = Path.Combine(outDir, "mesh.json");
        var binPath = Path.Combine(outDir, "skelmesh.bin");

        var vCount = 0;
        var iCount = 0;
        var bCount = 0;
        var extraUvCount = 0;
        var hasColors = false;
        var secCount = 0;
        var wroteBin = false;
        try
        {
            using var dto = new SkeletalMeshDto(mesh, ExplorerBridge.ToExportOptions());
            if (dto.LODs.Count > 0)
            {
                var lod = dto.LODs[0];
                var bones = dto.Bones ?? [];
                bCount = bones.Length;
                vCount = lod.Vertices.Length;
                iCount = lod.Indices.Length;
                secCount = lod.Sections.Length;

                var validExtraUvs = (lod.ExtraUvs ?? []).Where(e => e is not null && e.Length == vCount).ToList();
                extraUvCount = validExtraUvs.Count;

                byte[]? vColors = null;
                if (lod.VertexColors is { Length: > 0 } vcSets && vcSets[0].Colors is { } srcColors && srcColors.Length == vCount)
                {
                    hasColors = true;
                    vColors = new byte[vCount * 4];
                    for (var v = 0; v < vCount; v++)
                    {
                        vColors[v * 4 + 0] = srcColors[v].R;
                        vColors[v * 4 + 1] = srcColors[v].G;
                        vColors[v * 4 + 2] = srcColors[v].B;
                        vColors[v * 4 + 3] = srcColors[v].A;
                    }
                }

                var orderedSections = lod.Sections.OrderBy(s => s.MaterialIndex).ToArray();
                var reorderedIndices = new List<uint>(iCount);
                var sectionRecords = new (int MatIdx, int FirstIdx, int NumFaces, bool CastShadow)[orderedSections.Length];
                for (var si = 0; si < orderedSections.Length; si++)
                {
                    var sec = orderedSections[si];
                    var first = sec.FirstIndex;
                    var count = Math.Min(sec.NumFaces * 3, Math.Max(0, lod.Indices.Length - first));
                    var segLen = count - (count % 3);
                    var newFirst = reorderedIndices.Count;
                    for (var k = 0; k < segLen; k++)
                        reorderedIndices.Add(lod.Indices[first + k]);
                    sectionRecords[si] = (sec.MaterialIndex, newFirst, segLen / 3, sec.CastShadow);
                }

                using (var bw = new BinaryWriter(File.Create(binPath)))
                {
                    bw.Write(0x314D4B53u); // 'SKM1'
                    bw.Write(bCount);
                    bw.Write(vCount);
                    bw.Write(reorderedIndices.Count);
                    bw.Write(sectionRecords.Length);
                    bw.Write(extraUvCount);
                    bw.Write(hasColors ? 1 : 0);

                    foreach (var bone in bones)
                    {
                        var nameBytes = Encoding.UTF8.GetBytes(bone.Name ?? "");
                        bw.Write(nameBytes.Length);
                        bw.Write(nameBytes);
                        bw.Write(bone.ParentIndex);
                        bw.Write(bone.Transform.Translation.X);
                        bw.Write(bone.Transform.Translation.Y);
                        bw.Write(bone.Transform.Translation.Z);
                        bw.Write(bone.Transform.Rotation.X);
                        bw.Write(bone.Transform.Rotation.Y);
                        bw.Write(bone.Transform.Rotation.Z);
                        bw.Write(bone.Transform.Rotation.W);
                        bw.Write(bone.Transform.Scale3D.X);
                        bw.Write(bone.Transform.Scale3D.Y);
                        bw.Write(bone.Transform.Scale3D.Z);
                    }

                    foreach (var v in lod.Vertices)
                    {
                        bw.Write(v.Position.X);
                        bw.Write(v.Position.Y);
                        bw.Write(v.Position.Z);
                        bw.Write(v.Normal.X);
                        bw.Write(v.Normal.Y);
                        bw.Write(v.Normal.Z);
                        bw.Write(v.Tangent.X);
                        bw.Write(v.Tangent.Y);
                        bw.Write(v.Tangent.Z);
                        bw.Write(v.Tangent.W);
                        bw.Write(v.Uv.U);
                        bw.Write(v.Uv.V);

                        var infs = v.Influences
                            .Where(x => x.Weight > 0f && x.Bone < bCount)
                            .OrderByDescending(x => x.Weight)
                            .Take(12)
                            .ToArray();
                        var wSum = infs.Sum(x => x.Weight);
                        bw.Write((byte)infs.Length);
                        foreach (var inf in infs)
                        {
                            bw.Write(inf.Bone);
                            bw.Write(wSum > 1e-6f ? inf.Weight / wSum : 0f);
                        }
                    }

                    foreach (var extra in validExtraUvs)
                    {
                        for (var v = 0; v < vCount; v++)
                        {
                            bw.Write(extra[v].U);
                            bw.Write(extra[v].V);
                        }
                    }

                    if (vColors is not null)
                        bw.Write(vColors);

                    foreach (var idx in reorderedIndices)
                        bw.Write(idx);

                    foreach (var sec in sectionRecords)
                    {
                        bw.Write(sec.MatIdx);
                        bw.Write(sec.FirstIdx);
                        bw.Write(sec.NumFaces);
                        bw.Write((byte)(sec.CastShadow ? 1 : 0));
                    }
                }
                wroteBin = File.Exists(binPath);
            }
        }
        catch (Exception ex)
        {
            Console.Error.WriteLine($"[ExportSkeletalMesh] Failed to export geometry for '{mesh.Name}': {ex.Message}");
        }

        var exportedMaterials = new List<object>();
        var matsDir = Path.Combine(outDir, "Materials");
        if (ensureMaterialExported is null)
            Directory.CreateDirectory(matsDir);

        for (var i = 0; i < (mesh.Materials?.Length ?? 0); i++)
        {
            var mIdx = mesh.Materials![i];
            if (mIdx is not { IsNull: false } || !mIdx.TryLoad<UUnrealMaterial>(out var uMat) || uMat is null)
                continue;
            var matAsset = new MaterialAsset(uMat);
            string matJson, matT3d;
            if (ensureMaterialExported is not null)
            {
                (matJson, matT3d) = ensureMaterialExported(matAsset);
            }
            else
            {
                (matJson, matT3d) = GetOrExportMaterialFiles(matAsset, matsDir);
            }
            var slotName = (mesh.SkeletalMaterials is not null && i < mesh.SkeletalMaterials.Length)
                ? mesh.SkeletalMaterials[i].MaterialSlotName?.Text ?? $"Material_{i}"
                : $"Material_{i}";
            exportedMaterials.Add(new
            {
                SlotIndex = i,
                SlotName = slotName,
                Name = matAsset.Name,
                PackagePath = GetPakPackagePath(uMat),
                IsInstance = uMat is UMaterialInstance,
                MaterialJson = matJson,
                MaterialT3D = matT3d
            });
        }

        var payload = new
        {
            Name = mesh.Name,
            PackagePath = GetPakPackagePath(mesh),
            SkelMeshBin = wroteBin ? binPath : "",
            BoneCount = bCount,
            VertexCount = vCount,
            IndexCount = iCount,
            SectionCount = secCount,
            ExtraUvCount = extraUvCount,
            HasVertexColors = hasColors,
            Materials = exportedMaterials
        };
        File.WriteAllText(meshJsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        return (meshJsonPath, wroteBin, bCount, vCount, iCount, exportedMaterials.Count);
    }

    private static ExportOutcome ExportMaterial(MaterialAsset matAsset, Action<string>? log)
    {
        var kind = matAsset.CookedMaterial is UMaterialInstance ? "MaterialInstance" : "Material";
        var safeName = GetUniqueMaterialExportName(matAsset);
        var outDir = PrepareExportDir(kind, safeName);
        var (matJson, matT3d) = WriteMaterialFiles(matAsset, outDir);
        var cacheKey = BuildGlobalMaterialCacheKey(matAsset, out _);
        lock (GlobalMatCacheLock)
        {
            _globalExportedMaterialCache[cacheKey] = (matJson, matT3d);
        }

        var manifestPath = WriteManifestAndQueue(kind, matAsset.Name, GetPakPackagePath(matAsset.CookedMaterial, matAsset.Name), outDir, new Dictionary<string, string>
        {
            ["MaterialJson"] = matJson,
            ["MaterialT3D"] = matT3d
        });
        log?.Invoke($"[Export to Unreal] Exported {kind} '{matAsset.Name}' -> {outDir}");
        return new ExportOutcome(true, kind, matAsset.Name, outDir, manifestPath, $"Exported {kind} '{matAsset.Name}'");
    }

    private static List<object> ExtractNiagaraStoreParams(CUE4Parse.UE4.Assets.Objects.FStructFallback storeFb)
    {
        var result = new List<object>();
        var store = NiagaraParameterStoreData.FromStruct(storeFb);
        var buf = store.ParameterData;
        var diList = store.DataInterfaces;
        var diIdx = 0;
        foreach (var (_, entry) in store.Entries.OrderBy(kv => kv.Value.Offset))
        {
            var pType = entry.TypeName ?? string.Empty;
            var off = entry.Offset;
            object? val = null;
            string? diClass = null;
            if (pType.Contains("DataInterface", StringComparison.OrdinalIgnoreCase))
            {
                if (diIdx < diList.Count && diList[diIdx] is { } diObj)
                    diClass = diObj.ExportType;
                diIdx++;
            }
            else if (off >= 0 && buf.Length > 0)
            {
                if (pType.Contains("Float", StringComparison.OrdinalIgnoreCase) && off + 4 <= buf.Length)
                    val = BitConverter.ToSingle(buf, off);
                else if (pType.Contains("Bool", StringComparison.OrdinalIgnoreCase) && off + 4 <= buf.Length)
                    val = BitConverter.ToInt32(buf, off) != 0;
                else if (pType.Contains("Int", StringComparison.OrdinalIgnoreCase) && off + 4 <= buf.Length)
                    val = BitConverter.ToInt32(buf, off);
                else if (pType.Contains("Vector2", StringComparison.OrdinalIgnoreCase) && off + 8 <= buf.Length)
                    val = new[] { BitConverter.ToSingle(buf, off), BitConverter.ToSingle(buf, off + 4) };
                else if ((pType.Contains("LinearColor", StringComparison.OrdinalIgnoreCase) ||
                          pType.Contains("Vector4", StringComparison.OrdinalIgnoreCase) ||
                          pType.Contains("Quat", StringComparison.OrdinalIgnoreCase)) && off + 16 <= buf.Length)
                    val = new[]
                    {
                        BitConverter.ToSingle(buf, off), BitConverter.ToSingle(buf, off + 4),
                        BitConverter.ToSingle(buf, off + 8), BitConverter.ToSingle(buf, off + 12)
                    };
                else if ((pType.Contains("Vector3", StringComparison.OrdinalIgnoreCase) ||
                          pType.EndsWith("Vector", StringComparison.OrdinalIgnoreCase) ||
                          pType.EndsWith("Position", StringComparison.OrdinalIgnoreCase)) && off + 12 <= buf.Length)
                    val = new[]
                    {
                        BitConverter.ToSingle(buf, off), BitConverter.ToSingle(buf, off + 4),
                        BitConverter.ToSingle(buf, off + 8)
                    };
            }
            result.Add(new { entry.Name, Type = pType, Value = val, DataInterfaceClass = diClass });
        }
        return result;
    }

    private static string ExtractNiagaraVarTypeString(CUE4Parse.UE4.Assets.Objects.FStructFallback varFb)
    {
        if (varFb.TryGetValue(out CUE4Parse.UE4.Assets.Objects.FStructFallback typeDefFb, "TypeDefHandle") && typeDefFb is not null &&
            typeDefFb.TryGetValue(out CUE4Parse.UE4.Objects.UObject.FPackageIndex? clsIdx, "ClassStructOrEnum") && clsIdx is not null &&
            clsIdx.TryLoad(out var clsObj) && clsObj is not null)
        {
            return clsObj.Name;
        }
        if (varFb.TryGetValue(out CUE4Parse.UE4.Assets.Objects.FStructFallback typeDefFb2, "TypeDef") && typeDefFb2 is not null &&
            typeDefFb2.TryGetValue(out CUE4Parse.UE4.Objects.UObject.FPackageIndex? clsIdx2, "ClassStructOrEnum") && clsIdx2 is not null &&
            clsIdx2.TryLoad(out var clsObj2) && clsObj2 is not null)
        {
            return clsObj2.Name;
        }
        return "Float";
    }

    private static List<object> ExtractNpcParameters(UObject npcObj)
    {
        var list = new List<object>();
        if (npcObj.TryGetValue(out CUE4Parse.UE4.Objects.UObject.FPackageIndex? defIdx, "DefaultInstance") &&
            defIdx is not null && defIdx.TryLoad(out var defObj) && defObj is not null &&
            defObj.TryGetValue(out CUE4Parse.UE4.Assets.Objects.FStructFallback storeFb, "ParameterStorage") && storeFb is not null)
        {
            list = ExtractNiagaraStoreParams(storeFb);
        }

        // Also capture any Parameters declared on the collection that weren't in DefaultInstance.ParameterStorage
        var existingNames = new HashSet<string>(
            list.Select(x => x.GetType().GetProperty("Name")?.GetValue(x)?.ToString() ?? ""),
            StringComparer.OrdinalIgnoreCase);

        if (npcObj.TryGetValue(out CUE4Parse.UE4.Assets.Objects.FStructFallback[] paramArr, "Parameters") && paramArr is not null)
        {
            foreach (var pf in paramArr)
            {
                var pName = NiagaraParameterStoreData.SafeFName(pf, "Name");
                if (string.IsNullOrEmpty(pName) || existingNames.Contains(pName)) continue;
                var pType = ExtractNiagaraVarTypeString(pf);
                list.Add(new { Name = pName, Type = pType, Value = (object?)null, DataInterfaceClass = (string?)null });
                existingNames.Add(pName);
            }
        }
        return list;
    }

    private static ExportOutcome ExportNiagaraParameterCollection(UObject npcObj, IFileProvider? provider, Action<string>? log)
    {
        var safeName = SanitizeName(npcObj.Name);
        var outDir = PrepareExportDir("NiagaraParameterCollection", safeName);
        var nsName = "";
        if (npcObj.TryGetValue(out FName nsFn, "Namespace") && !nsFn.IsNone) nsName = nsFn.Text;

        string? sourceMpcPath = null;
        if (npcObj.TryGetValue(out CUE4Parse.UE4.Objects.UObject.FPackageIndex? mpcIdx, "SourceMaterialCollection") &&
            mpcIdx is not null && mpcIdx.TryLoad(out var mpcObj) && mpcObj is not null)
        {
            sourceMpcPath = GetPakPackagePath(mpcObj);
        }

        var parameters = ExtractNpcParameters(npcObj);
        var jsonPath = Path.Combine(outDir, "npc.json");
        var payload = new
        {
            Name = npcObj.Name,
            ClassName = npcObj.ExportType,
            PackagePath = GetPakPackagePath(npcObj),
            Namespace = nsName,
            SourceMaterialCollection = sourceMpcPath,
            Parameters = parameters
        };
        File.WriteAllText(jsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        var manifestPath = WriteManifestAndQueue("NiagaraParameterCollection", npcObj.Name, GetPakPackagePath(npcObj), outDir,
            new Dictionary<string, string> { ["NpcJson"] = jsonPath });
        log?.Invoke($"[Export to Unreal] Exported NiagaraParameterCollection '{npcObj.Name}' (ns='{nsName}', {parameters.Count} params) -> {outDir}");
        return new ExportOutcome(true, "NiagaraParameterCollection", npcObj.Name, outDir, manifestPath, $"Exported NiagaraParameterCollection '{npcObj.Name}'");
    }

    private static ExportOutcome ExportNiagaraParameterCollectionInstance(UObject npciObj, IFileProvider? provider, Action<string>? log)
    {
        var safeName = SanitizeName(npciObj.Name);
        var outDir = PrepareExportDir("NiagaraParameterCollectionInstance", safeName);
        string? parentNpcJson = null;
        string? parentNpcPkgPath = null;
        if (npciObj.TryGetValue(out CUE4Parse.UE4.Objects.UObject.FPackageIndex? colIdx, "Collection") &&
            colIdx is not null && colIdx.TryLoad(out var colObj) && colObj is not null)
        {
            parentNpcPkgPath = GetPakPackagePath(colObj);
            var parentRes = ExportNiagaraParameterCollection(colObj, provider, log);
            if (parentRes.Success)
                parentNpcJson = Path.Combine(parentRes.OutputDirectory, "npc.json");
        }

        var parameters = new List<object>();
        if (npciObj.TryGetValue(out CUE4Parse.UE4.Assets.Objects.FStructFallback storeFb, "ParameterStorage") && storeFb is not null)
            parameters = ExtractNiagaraStoreParams(storeFb);

        var overridden = new List<string>();
        if (npciObj.TryGetValue(out CUE4Parse.UE4.Assets.Objects.FStructFallback[] ovArr, "OverridenParameters") && ovArr is not null)
        {
            foreach (var ov in ovArr)
            {
                var n = NiagaraParameterStoreData.SafeFName(ov, "Name");
                if (!string.IsNullOrEmpty(n)) overridden.Add(n);
            }
        }

        var jsonPath = Path.Combine(outDir, "npci.json");
        var payload = new
        {
            Name = npciObj.Name,
            ClassName = npciObj.ExportType,
            PackagePath = GetPakPackagePath(npciObj),
            ParentNpcPackagePath = parentNpcPkgPath,
            ParentNpcJson = parentNpcJson,
            OverridenParameters = overridden,
            Parameters = parameters
        };
        File.WriteAllText(jsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        var manifestPath = WriteManifestAndQueue("NiagaraParameterCollectionInstance", npciObj.Name, GetPakPackagePath(npciObj), outDir,
            new Dictionary<string, string> { ["NpcInstanceJson"] = jsonPath });
        log?.Invoke($"[Export to Unreal] Exported NiagaraParameterCollectionInstance '{npciObj.Name}' ({parameters.Count} params, {overridden.Count} overrides) -> {outDir}");
        return new ExportOutcome(true, "NiagaraParameterCollectionInstance", npciObj.Name, outDir, manifestPath, $"Exported NiagaraParameterCollectionInstance '{npciObj.Name}'");
    }

    private static ExportOutcome ExportNiagara(UObject niagaraObj, Action<string>? log)
    {
        var safeName = SanitizeName(niagaraObj.Name);
        var outDir = PrepareExportDir("Niagara", safeName);
        var meshesDir = Path.Combine(outDir, "Meshes");
        var matsDir = Path.Combine(outDir, "Materials");
        Directory.CreateDirectory(meshesDir);
        Directory.CreateDirectory(matsDir);

        var exportedMeshes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var exportedMats = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var niagaraJsonPath = WriteNiagaraFiles(niagaraObj, outDir, meshesDir, matsDir, exportedMeshes, exportedMats);

        var manifestPath = WriteManifestAndQueue("Niagara", niagaraObj.Name, GetPakPackagePath(niagaraObj), outDir, new Dictionary<string, string>
        {
            ["NiagaraJson"] = niagaraJsonPath
        });
        log?.Invoke($"[Export to Unreal] Exported Niagara '{niagaraObj.Name}' ({exportedMeshes.Count} meshes, {exportedMats.Count} materials + textures) -> {outDir}");
        return new ExportOutcome(true, "Niagara", niagaraObj.Name, outDir, manifestPath, $"Exported Niagara '{niagaraObj.Name}'");
    }

    private static string WriteNiagaraFiles(
        UObject niagaraObj,
        string outDir,
        string meshesDir,
        string matsDir,
        Dictionary<string, string> exportedMeshes,
        Dictionary<string, string> exportedMats)
    {
        var asset = niagaraObj.ExportType is "NiagaraSystem" or "NiagaraEmitter"
            ? new NiagaraAsset(niagaraObj, niagaraObj.Name)
            : new NiagaraAsset(niagaraObj);
        var sysObj = asset.SystemAsset ?? niagaraObj;
        var niagaraJsonPath = Path.Combine(outDir, "niagara.json");
        var texDir = Path.Combine(outDir, "Textures");
        Directory.CreateDirectory(texDir);

        string? EnsureMat(MaterialAsset? mat)
        {
            if (mat is null) return null;
            var key = mat.CookedMaterial?.GetPathName() ?? mat.Name;
            if (exportedMats.TryGetValue(key, out var existing))
                return existing;
            var (mJson, _) = GetOrExportMaterialFiles(mat, matsDir);
            exportedMats[key] = mJson;
            return mJson;
        }

        static object[]? SampleVm(NiagaraEmitterVmSimulation? vmSim, bool isMesh)
        {
            if (vmSim is null) return null;
            var times = new[] { 0.1f, 0.5f, 1.0f };
            var result = new List<object>(times.Length);
            foreach (var t in times)
            {
                if (!vmSim.TrySimulate(t, out var parts) || parts.Length == 0)
                {
                    result.Add(new { Time = t, Count = 0, Particles = Array.Empty<object>() });
                    continue;
                }
                var take = Math.Min(parts.Length, 4);
                var pList = new List<object>(take);
                for (var i = 0; i < take; i++)
                {
                    var p = parts[i];
                    pList.Add(new
                    {
                        Pos = new[] { p.Position.X, p.Position.Y, p.Position.Z },
                        Color = new[] { p.Color.X, p.Color.Y, p.Color.Z, p.Color.W },
                        Scale = isMesh ? new[] { p.Scale.X, p.Scale.Y, p.Scale.Z } : new[] { p.SpriteSize.X, p.SpriteSize.Y, 1f },
                        Age = p.NormalizedAge,
                        Dyn = new[] { p.DynamicMaterialParameter.X, p.DynamicMaterialParameter.Y, p.DynamicMaterialParameter.Z, p.DynamicMaterialParameter.W }
                    });
                }
                result.Add(new { Time = t, Count = parts.Length, Particles = pList });
            }
            return result.ToArray();
        }

        static object? SerializeFloatCurve(NiagaraFloatCurve? curve)
        {
            if (curve is null || curve.Lut.Length == 0) return null;
            // Preserve every cooked LUT sample. Capping this at 16 keys changes
            // Niagara curve evaluation and is especially visible on GPU emitters.
            var count = curve.Lut.Length;
            var keys = new List<object>(count);
            for (var i = 0; i < count; i++)
            {
                var t = count > 1 ? (float)i / (count - 1) : 0f;
                keys.Add(new { Time = t, Value = curve.Sample(t) });
            }
            return new { curve.Name, Keys = keys };
        }

        static object? SerializeColorCurve(NiagaraColorCurve? curve)
        {
            if (curve is null || curve.Lut.Length < 4) return null;
            var sampleCount = curve.Lut.Length / 4;
            var count = sampleCount;
            var keys = new List<object>(count);
            for (var i = 0; i < count; i++)
            {
                var t = count > 1 ? (float)i / (count - 1) : 0f;
                var c = curve.Sample(t);
                keys.Add(new { Time = t, R = c.X, G = c.Y, B = c.Z, A = c.W });
            }
            return new { curve.Name, Keys = keys };
        }

        static (int count, System.Numerics.Vector3 posMin, System.Numerics.Vector3 posMax, System.Numerics.Vector3 velAvg, System.Numerics.Vector3 scaleAvg, float dyn3, float spriteRot) ExtractVmStats(NiagaraEmitterVmSimulation? vmSim, float sampleTime, bool isMesh)
        {
            if (vmSim is null || !vmSim.TrySimulate(sampleTime, out var parts) || parts.Length == 0)
                return (0, System.Numerics.Vector3.Zero, System.Numerics.Vector3.Zero, System.Numerics.Vector3.Zero, System.Numerics.Vector3.One, 0f, 0f);
            var pMin = new System.Numerics.Vector3(float.MaxValue);
            var pMax = new System.Numerics.Vector3(float.MinValue);
            var vSum = System.Numerics.Vector3.Zero;
            var sSum = System.Numerics.Vector3.Zero;
            float d3Sum = 0f, rotSum = 0f;
            foreach (var p in parts)
            {
                pMin = System.Numerics.Vector3.Min(pMin, p.Position);
                pMax = System.Numerics.Vector3.Max(pMax, p.Position);
                vSum += p.Velocity;
                sSum += isMesh ? p.Scale : new System.Numerics.Vector3(p.SpriteSize.X, p.SpriteSize.Y, 1f);
                d3Sum += p.DynamicMaterialParameter.Z;
                rotSum += p.SpriteRotation;
            }
            float inv = 1f / parts.Length;
            return (parts.Length, pMin, pMax, vSum * inv, sSum * inv, d3Sum * inv, rotSum * inv);
        }

        var spriteList = new List<object>();
        foreach (var se in asset.SpriteEmitters)
        {
            string? texPath = null;
            if (se.SpriteTexture is not null && !IsRenderTargetObject(se.SpriteTexture))
            {
                if (_sharedTexCache.Value is { } stc)
                {
                    var pkgPath = GetPakPackagePath(se.SpriteTexture);
                    var lookupKey = !string.IsNullOrWhiteSpace(se.SpriteTexture.GetPathName()) ? se.SpriteTexture.GetPathName()! : (!string.IsNullOrWhiteSpace(pkgPath) ? $"{pkgPath}:{se.SpriteTexture.Name}" : se.SpriteTexture.Name);
                    if (stc.ByLookupKey.TryGetValue(lookupKey, out var cached) && File.Exists(cached.PngPath))
                    {
                        texPath = cached.PngPath;
                    }
                    else
                    {
                        var texKey = stc.ResolveOrReserveKey(lookupKey, se.SpriteTexture.Name);
                        if (TrySaveTexturePng(se.SpriteTexture, stc.TexDir, texKey) is { } savedPng)
                        {
                            stc.ByLookupKey[lookupKey] = (texKey, savedPng, null);
                            texPath = savedPng;
                        }
                    }
                }
                else
                {
                    texPath = TrySaveTexturePng(se.SpriteTexture, texDir);
                }
            }
            var matJson = EnsureMat(se.Material);
            var vmSamples = SampleVm(se.VmSimulation, isMesh: false);
            var (vmCount, pMin, pMax, velAvg, scaleAvg, vmDyn3, spriteRotAvg) = ExtractVmStats(se.VmSimulation, MathF.Max(0.5f, se.Lifetime * 0.5f), isMesh: false);
            // Recover true spawn-origin bounding box using young particles (or velocity back-projection)
            // so drifting smoke/steam sprites aren't spawned across their entire drifted cloud.
            var boxSize = vmCount > 1 ? pMax - pMin : System.Numerics.Vector3.Zero;
            var boxCenter = vmCount > 1 ? (pMin + pMax) * 0.5f : System.Numerics.Vector3.Zero;
            if (se.VmSimulation is not null && vmCount > 1 && velAvg.LengthSquared() > 4f &&
                se.VmSimulation.TrySimulate(MathF.Max(0.5f, se.Lifetime * 0.5f), out var driftParts) && driftParts.Length > 1)
            {
                var youngMin = new System.Numerics.Vector3(float.MaxValue);
                var youngMax = new System.Numerics.Vector3(float.MinValue);
                int youngCount = 0;
                foreach (var dp in driftParts)
                {
                    if (dp.NormalizedAge < 0.2f)
                    {
                        youngMin = System.Numerics.Vector3.Min(youngMin, dp.Position);
                        youngMax = System.Numerics.Vector3.Max(youngMax, dp.Position);
                        youngCount++;
                    }
                }
                if (youngCount >= 2 && (youngMax - youngMin).LengthSquared() < boxSize.LengthSquared())
                {
                    boxSize = youngMax - youngMin;
                    boxCenter = (youngMin + youngMax) * 0.5f;
                }
                else
                {
                    var sMin = new System.Numerics.Vector3(float.MaxValue);
                    var sMax = new System.Numerics.Vector3(float.MinValue);
                    foreach (var dp in driftParts)
                    {
                        var ageSec = dp.NormalizedAge * MathF.Max(0.1f, se.Lifetime);
                        var estOrigin = dp.Position - dp.Velocity * ageSec;
                        sMin = System.Numerics.Vector3.Min(sMin, estOrigin);
                        sMax = System.Numerics.Vector3.Max(sMax, estOrigin);
                    }
                    var estSize = sMax - sMin;
                    if (estSize.LengthSquared() < boxSize.LengthSquared())
                    {
                        boxSize = estSize;
                        boxCenter = (sMin + sMax) * 0.5f;
                    }
                }
            }
            var effMax = Math.Max(se.MaxParticles, vmCount);
            var spawnRate = effMax / MathF.Max(0.1f, se.Lifetime);

            // Use VM-simulated sprite size when available so emitters like NS_Mole_Bridge_Bubbles aren't tiny
            var effSizeX = se.SpriteSize.X * se.SizeMultiplier;
            var effSizeY = se.SpriteSize.Y * se.SizeMultiplier;
            var activeScaleCurve = se.UniformSizeCurve ?? se.ScaleFactorCurve;
            if (vmCount > 0 && scaleAvg.X > 1f)
            {
                var midCurve = activeScaleCurve is not null ? MathF.Max(0.15f, activeScaleCurve.Sample(0.5f)) : 1f;
                var vmBaseX = scaleAvg.X / midCurve;
                var vmBaseY = (scaleAvg.Y > 1f ? scaleAvg.Y : scaleAvg.X) / midCurve;
                if (vmBaseX > effSizeX * 1.25f || effSizeX <= 1f)
                {
                    effSizeX = vmBaseX;
                    effSizeY = vmBaseY;
                }
            }

            // Detect Sphere / Cylinder / Hollow Ring spawn shape and tangential Vortex motion from VM particle distribution
            var effSpawnRadius = se.SpawnRadius;
            var effInnerRadius = 0f;
            var effLineLen = se.VerticalLineLength;
            var effOriginOffset = se.OriginOffset;
            var effVortexSpeed = 0f;
            var effColor = new[] { se.Color.X, se.Color.Y, se.Color.Z, se.Color.W * se.AlphaMultiplier };
            object? vmColorCurveObj = null;
            if (se.VmSimulation is not null && vmCount >= 4 &&
                se.VmSimulation.TrySimulate(MathF.Max(0.5f, se.Lifetime * 0.5f), out var vmParts) && vmParts.Length >= 4)
            {
                // Detect swirling/orbiting vortex motion around Z axis (cross product of radial XY and velocity XY)
                float tangSum = 0f;
                int tangCnt = 0;
                foreach (var vp in vmParts)
                {
                    float dx = vp.Position.X - boxCenter.X;
                    float dy = vp.Position.Y - boxCenter.Y;
                    float r = MathF.Sqrt(dx * dx + dy * dy);
                    if (r > 20f)
                    {
                        // Signed tangential speed: (rx * vy - ry * vx) / r
                        tangSum += (dx * vp.Velocity.Y - dy * vp.Velocity.X) / r;
                        tangCnt++;
                    }
                }
                if (tangCnt >= 4)
                {
                    float avgTang = tangSum / tangCnt;
                    if (MathF.Abs(avgTang) > 15f)
                        effVortexSpeed = avgTang;
                }
                // Recover true VM particle color / color-over-life when ColorCurve wasn't explicitly parsed (e.g. NS_Mole_Bridge_Bubbles)
                if (se.ColorCurve is null)
                {
                    var cSum = System.Numerics.Vector4.Zero;
                    foreach (var vp in vmParts) cSum += vp.Color;
                    var cAvg = cSum / vmParts.Length;
                    bool isNonWhite = MathF.Abs(cAvg.X - 1f) > 0.08f || MathF.Abs(cAvg.Y - 1f) > 0.08f || MathF.Abs(cAvg.Z - 1f) > 0.08f;
                    if (isNonWhite && (cAvg.X + cAvg.Y + cAvg.Z) > 0.05f)
                    {
                        effColor = new[] { cAvg.X, cAvg.Y, cAvg.Z, Math.Clamp(cAvg.W, 0.05f, 1f) };
                        // Build a 12-key age-sorted ColorCurve from VM particles when color varies across age
                        var bins = new System.Numerics.Vector4[12];
                        var counts = new int[12];
                        foreach (var vp in vmParts)
                        {
                            int b = Math.Clamp((int)(vp.NormalizedAge * 11.99f), 0, 11);
                            bins[b] += vp.Color;
                            counts[b]++;
                        }
                        int populated = counts.Count(c => c > 0);
                        if (populated >= 3)
                        {
                            var keys = new List<object>(populated);
                            for (int b = 0; b < 12; b++)
                            {
                                if (counts[b] == 0) continue;
                                var bc = bins[b] / counts[b];
                                keys.Add(new { Time = b / 11f, R = bc.X, G = bc.Y, B = bc.Z, A = Math.Clamp(bc.W, 0.05f, 1f) });
                            }
                            vmColorCurveObj = new { Name = $"{se.EmitterName}.VmColorCurve", Keys = keys };
                        }
                    }
                }

                if (effSpawnRadius <= 1f && boxSize.X > 10f && boxSize.Y > 10f)
                {
                    var xyAspect = boxSize.X / MathF.Max(1f, boxSize.Y);
                    if (xyAspect is >= 0.75f and <= 1.35f)
                    {
                        var approxRad = 0.25f * (boxSize.X + boxSize.Y);
                        float maxRxy = 0f, minRxy = float.MaxValue, maxR3d = 0f;
                        foreach (var vp in vmParts)
                        {
                            var dx = vp.Position.X - boxCenter.X;
                            var dy = vp.Position.Y - boxCenter.Y;
                            var dz = vp.Position.Z - boxCenter.Z;
                            var rxy = MathF.Sqrt(dx * dx + dy * dy);
                            var r3d = MathF.Sqrt(dx * dx + dy * dy + dz * dz);
                            if (rxy > maxRxy) maxRxy = rxy;
                            if (rxy < minRxy) minRxy = rxy;
                            if (r3d > maxR3d) maxR3d = r3d;
                        }
                        // A box has corners at sqrt(2)*R ≈ 1.414*R; a cylinder/sphere has maxR <= ~1.12*R
                        if (maxRxy <= approxRad * 1.18f)
                        {
                            effSpawnRadius = maxRxy;
                            if (minRxy < maxRxy && minRxy > maxRxy * 0.32f)
                                effInnerRadius = minRxy;
                            var zAspect = boxSize.Z / MathF.Max(1f, approxRad * 2f);
                            effLineLen = (zAspect is >= 0.75f and <= 1.35f && maxR3d <= approxRad * 1.18f) ? 0f : MathF.Max(boxSize.Z, 2f);
                            if (effOriginOffset.LengthSquared() < 1e-4f)
                                effOriginOffset = boxCenter;
                        }
                    }
                }
            }

            spriteList.Add(new
            {
                se.EmitterName,
                se.Enabled,
                se.LocalSpace,
                MaxParticles = effMax,
                SpawnRate = spawnRate,
                se.Lifetime,
                SpriteSize = new[] { effSizeX, effSizeY },
                se.SizeMultiplier,
                Color = effColor,
                se.ColorBrightness,
                se.AlphaMultiplier,
                SpawnRadius = effSpawnRadius,
                InnerRadius = effInnerRadius,
                VortexSpeed = effVortexSpeed,
                VerticalLineLength = effLineLen,
                se.VerticalOffsetZ,
                se.TurbulenceStrength,
                OriginOffset = new[] { effOriginOffset.X, effOriginOffset.Y, effOriginOffset.Z },
                BoxSize = new[] { boxSize.X, boxSize.Y, boxSize.Z },
                BoxCenter = new[] { boxCenter.X, boxCenter.Y, boxCenter.Z },
                VelAvg = new[] { velAvg.X, velAvg.Y, velAvg.Z },
                SpriteRotation = spriteRotAvg,
                se.VelocitySpeed,
                se.GravityZ,
                se.TimeScale,
                se.IsRibbon,
                se.RibbonWidth,
                se.SubImageBlend,
                se.HasExplicitSimData,
                se.IsGpuCompute,
                PivotInUVSpace = new[] { se.PivotInUVSpace.X, se.PivotInUVSpace.Y },
                SubImageSize = new[] { se.SubImageSize.X, se.SubImageSize.Y },
                ColorCurve = SerializeColorCurve(se.ColorCurve) ?? vmColorCurveObj,
                ScaleCurve = SerializeFloatCurve(se.UniformSizeCurve ?? se.ScaleFactorCurve),
                LatheProfileCurve = SerializeFloatCurve(se.LatheProfileCurve),
                ScaleRgbCurve = SerializeFloatCurve(se.ScaleRgbCurve),
                AlphaCurve = SerializeFloatCurve(se.AlphaCurve),
                DynamicParam1Curve = SerializeFloatCurve(se.DynamicParam1Curve),
                DynamicParam2Curve = SerializeFloatCurve(se.DynamicParam2Curve),
                DynamicParam3 = vmDyn3,
                VmSamples = vmSamples,
                Baked = NiagaraMotionBaker.Bake(asset, se.VmSimulation, isMesh: false, se.Lifetime, se.OriginOffset, se.SizeMultiplier),
                VmHlsl = NiagaraVmHlslLifter.TryLiftEmitter(se.VmSimulation, 1),
                TextureFile = texPath,
                TexturePackagePath = se.SpriteTexture is not null ? GetPakPackagePath(se.SpriteTexture) : null,
                MaterialName = se.Material?.Name,
                MaterialJson = matJson
            });
        }

        var meshList = new List<object>();
        foreach (var me in asset.MeshEmitters)
        {
            var mKey = me.Mesh.GetPathName();
            if (!exportedMeshes.TryGetValue(mKey, out var meshJson))
            {
                var mDir = Path.Combine(meshesDir, SanitizeName(me.Mesh.Name));
                Directory.CreateDirectory(mDir);
                meshJson = WriteStaticMeshFiles(me.Mesh, mDir, matsDir, exportedMats);
                exportedMeshes[mKey] = meshJson;
            }
            var matJson = EnsureMat(me.Material);
            var vmSamples = SampleVm(me.VmSimulation, isMesh: true);
            var effMax = me.MaxParticles;
            var effScale = new[] { me.Scale.X * me.ScaleMultiplier, me.Scale.Y * me.ScaleMultiplier, me.Scale.Z * me.ScaleMultiplier };
            var posZRange = new[] { 0f, 0f };
            var dynParam3 = 0f;
            var (meCount, pMin, pMax, velAvg, scaleAvg, vmDyn3, _) = ExtractVmStats(me.VmSimulation, MathF.Max(0.5f, me.Lifetime * 0.5f), isMesh: true);
            var boxSize = meCount > 1 ? pMax - pMin : System.Numerics.Vector3.Zero;
            var boxCenter = meCount > 1 ? (pMin + pMax) * 0.5f : System.Numerics.Vector3.Zero;
            var effFacingMode = me.FacingMode;
            if (meCount > 0)
            {
                effMax = Math.Max(effMax, meCount);
                if (me.Scale == System.Numerics.Vector3.One && me.ScaleMultiplier == 1.0f && scaleAvg.LengthSquared() > 1e-5f)
                    effScale = new[] { scaleAvg.X, scaleAvg.Y, scaleAvg.Z };
                if (pMax.Z > pMin.Z) posZRange = new[] { pMin.Z, pMax.Z };
                dynParam3 = vmDyn3;
            }
            // Only synthesize a VM Scale-over-Age curve when the cooked emitter has no explicit ScaleFactorCurve
            object? vmMeshScaleCurveObj = null;
            if (me.ScaleFactorCurve is null && me.VmSimulation is not null && meCount >= 6 &&
                me.VmSimulation.TrySimulate(MathF.Max(0.5f, me.Lifetime * 0.5f), out var meVmParts) && meVmParts.Length >= 6)
            {
                float maxSclX = 0f, minSclX = float.MaxValue;
                foreach (var mp in meVmParts)
                {
                    if (mp.Scale.X > maxSclX) maxSclX = mp.Scale.X;
                    if (mp.Scale.X < minSclX) minSclX = mp.Scale.X;
                }
                if (maxSclX > 0.05f && (maxSclX - minSclX) / maxSclX > 0.15f)
                {
                    effScale = new[] { maxSclX, maxSclX, effScale[2] };
                    var sBins = new float[16];
                    var sCnt = new int[16];
                    foreach (var mp in meVmParts)
                    {
                        int b = Math.Clamp((int)(mp.NormalizedAge * 15.99f), 0, 15);
                        sBins[b] += mp.Scale.X / maxSclX;
                        sCnt[b]++;
                    }
                    int pop = sCnt.Count(c => c > 0);
                    if (pop >= 4)
                    {
                        var keys = new List<object>(pop);
                        for (int b = 0; b < 16; b++)
                        {
                            if (sCnt[b] == 0) continue;
                            keys.Add(new { Time = b / 15f, Value = sBins[b] / sCnt[b] });
                        }
                        vmMeshScaleCurveObj = new { Name = $"{me.EmitterName}.VmScaleCurve", Keys = keys };
                    }
                }
            }
            var variantCount = Math.Max(1, me.MeshVariantCount);
            var perVariantMax = Math.Max(1, (int) MathF.Round(effMax / (float) variantCount));
            var spawnRate = (effMax / (float) variantCount) / MathF.Max(0.1f, me.Lifetime);
            var bakedMesh = NiagaraMotionBaker.Bake(asset, me.VmSimulation, isMesh: true, me.Lifetime, System.Numerics.Vector3.Zero, 1f);
            if (bakedMesh is not null && variantCount > 1)
            {
                bakedMesh.SpawnRate = MathF.Max(0.01f, bakedMesh.SpawnRate / variantCount);
                bakedMesh.MaxParticles = Math.Max(1, (int) MathF.Ceiling(bakedMesh.MaxParticles / (float) variantCount));
            }
            meshList.Add(new
            {
                me.EmitterName,
                me.Enabled,
                me.LocalSpace,
                MaxParticles = perVariantMax,
                SpawnRate = spawnRate,
                MeshVariantCount = variantCount,
                me.Lifetime,
                Scale = effScale,
                StartOffset = new[] { me.StartOffset.X, me.StartOffset.Y, me.StartOffset.Z },
                PosZRange = posZRange,
                BoxSize = new[] { boxSize.X, boxSize.Y, boxSize.Z },
                BoxCenter = new[] { boxCenter.X, boxCenter.Y, boxCenter.Z },
                VelAvg = new[] { velAvg.X, velAvg.Y, velAvg.Z },
                HasVm = meCount > 0,
                DynamicParam3 = dynParam3,
                RotationEuler = new[] { me.RotationEuler.X, me.RotationEuler.Y, me.RotationEuler.Z },
                SpinSpeedEuler = new[] { me.SpinSpeedEuler.X, me.SpinSpeedEuler.Y, me.SpinSpeedEuler.Z },
                TravelVector = new[] { me.TravelVector.X, me.TravelVector.Y, me.TravelVector.Z },
                Color = new[] { me.Color.X, me.Color.Y, me.Color.Z, me.Color.W * me.AlphaMultiplier },
                me.GravityZ,
                me.TimeScale,
                me.PhaseSpread,
                FacingMode = effFacingMode,
                me.LockedAxisEnable,
                LockedAxis = new[] { me.LockedAxis.X, me.LockedAxis.Y, me.LockedAxis.Z },
                me.LockedAxisSpace,
                ColorCurve = SerializeColorCurve(me.ColorCurve),
                ScaleCurve = vmMeshScaleCurveObj ?? SerializeFloatCurve(me.ScaleFactorCurve),
                ScaleRgbCurve = SerializeFloatCurve(me.ScaleRgbCurve),
                AlphaCurve = SerializeFloatCurve(me.AlphaCurve),
                PositionCurve = SerializeFloatCurve(me.PositionCurve),
                DynamicParam1Curve = SerializeFloatCurve(me.DynamicParam1Curve),
                DynamicParam2Curve = SerializeFloatCurve(me.DynamicParam2Curve),
                VmSamples = SampleVm(me.VmSimulation, isMesh: true),
                Baked = bakedMesh,
                VmHlsl = NiagaraVmHlslLifter.TryLiftEmitter(me.VmSimulation, variantCount),
                MeshName = me.Mesh.Name,
                MeshPath = mKey,
                MeshJson = meshJson,
                MaterialName = me.Material?.Name,
                MaterialJson = matJson
            });
        }

        var lightList = asset.LightEmitters.Select(le => new
        {
            le.EmitterName,
            le.Enabled,
            Color = new[] { le.Color.X, le.Color.Y, le.Color.Z },
            le.Intensity,
            le.DefaultRadius,
            le.RadiusScale
        }).ToList();

        // Extract exposed User.* parameters so users can tweak them inside UE5 Niagara System / Component Details.
        var userParams = new List<object>();
        if (sysObj.TryGetValue(out CUE4Parse.UE4.Assets.Objects.FStructFallback exposedFb, "ExposedParameters") && exposedFb is not null)
        {
            var exposedStore = NiagaraParameterStoreData.FromStruct(exposedFb);
            var diList = exposedStore.DataInterfaces;
            var diIdx = 0;
            foreach (var (_, entry) in exposedStore.Entries.OrderBy(kv => kv.Value.Offset))
            {
                var pType = entry.TypeName ?? string.Empty;
                var off = entry.Offset;
                object? val = null;
                string? diClass = null;
                var buf = exposedStore.ParameterData;
                if (pType.Contains("DataInterface", StringComparison.OrdinalIgnoreCase))
                {
                    if (diIdx < diList.Count && diList[diIdx] is { } diObj)
                        diClass = diObj.ExportType;
                    diIdx++;
                }
                else if (off >= 0 && buf.Length > 0)
                {
                    if (pType.Contains("Float", StringComparison.OrdinalIgnoreCase) && off + 4 <= buf.Length)
                        val = BitConverter.ToSingle(buf, off);
                    else if (pType.Contains("Bool", StringComparison.OrdinalIgnoreCase) && off + 4 <= buf.Length)
                        val = BitConverter.ToInt32(buf, off) != 0;
                    else if (pType.Contains("Int", StringComparison.OrdinalIgnoreCase) && off + 4 <= buf.Length)
                        val = BitConverter.ToInt32(buf, off);
                    else if (pType.Contains("Vector2", StringComparison.OrdinalIgnoreCase) && off + 8 <= buf.Length)
                        val = new[] { BitConverter.ToSingle(buf, off), BitConverter.ToSingle(buf, off + 4) };
                    else if ((pType.Contains("LinearColor", StringComparison.OrdinalIgnoreCase) ||
                              pType.Contains("Vector4", StringComparison.OrdinalIgnoreCase) ||
                              pType.Contains("Quat", StringComparison.OrdinalIgnoreCase)) && off + 16 <= buf.Length)
                        val = new[]
                        {
                            BitConverter.ToSingle(buf, off), BitConverter.ToSingle(buf, off + 4),
                            BitConverter.ToSingle(buf, off + 8), BitConverter.ToSingle(buf, off + 12)
                        };
                    else if ((pType.Contains("Vector3", StringComparison.OrdinalIgnoreCase) ||
                              pType.EndsWith("Vector", StringComparison.OrdinalIgnoreCase) ||
                              pType.EndsWith("Position", StringComparison.OrdinalIgnoreCase)) && off + 12 <= buf.Length)
                        val = new[]
                        {
                            BitConverter.ToSingle(buf, off), BitConverter.ToSingle(buf, off + 4),
                            BitConverter.ToSingle(buf, off + 8)
                        };
                }
                userParams.Add(new
                {
                    entry.Name,
                    Type = pType,
                    Value = val,
                    DataInterfaceClass = diClass
                });
            }
        }

        var payload = new
        {
            Name = sysObj.Name,
            ClassName = sysObj.ExportType,
            PackagePath = GetPakPackagePath(sysObj),
            UserParameters = userParams,
            SpriteEmitters = spriteList,
            MeshEmitters = meshList,
            LightEmitters = lightList,
            EmptyEmitters = asset.EmptyEmitters,
            UnsupportedRenderers = asset.UnsupportedRenderers,
            ImportCompleteness = new
            {
                UnsupportedRendererCount = asset.UnsupportedRenderers.Count,
                UserParameterCount = userParams.Count,
                HasGpuEmitters = asset.SpriteEmitters.Any(x => x.IsGpuCompute) || asset.MeshEmitters.Any(x => x.IsGpuCompute),
                IsReducedDescriptorExport = true
            }
        };
        File.WriteAllText(niagaraJsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        return niagaraJsonPath;
    }

    private static (string MatJsonPath, string MatT3dPath) WriteMaterialFiles(
        MaterialAsset matAsset,
        string outDir,
        HashSet<string>? visitedMaterials = null,
        bool forceAsVariantRoot = false,
        MaterialAsset? variantSourceMat = null,
        string? variantExportNameOverride = null,
        string? variantPermKey = null)
    {
        visitedMaterials ??= new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var propsSource = variantSourceMat ?? matAsset;
        var rootAsset = matAsset.RootMaterialAsset();
        var rootVisitId = rootAsset.CookedMaterial?.GetPathName() ?? rootAsset.Name;
        var visitKey = forceAsVariantRoot && !string.IsNullOrEmpty(variantPermKey)
            ? $"__PERM__:{rootVisitId}:{variantPermKey}"
            : (matAsset.CookedMaterial?.GetPathName() ?? matAsset.Name);
        visitedMaterials.Add(visitKey);

        using var _texScope = BeginSharedTextureCache(Path.Combine(outDir, "Textures"));
        var sharedTex = _sharedTexCache.Value;
        var texDir = sharedTex?.TexDir ?? Path.Combine(outDir, "Textures");
        if (sharedTex is null)
            Directory.CreateDirectory(texDir);

        var graph = UeMaterialGraphBuilder.Build(propsSource);
        var t3d = UeMaterialGraphBuilder.ExportToUeT3D(graph);
        var t3dPath = Path.Combine(outDir, "material_nodes.t3d");
        File.WriteAllText(t3dPath, t3d);

        var exportedTextures = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var exportedTexturePaths = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var exportedTextureMetadata = new Dictionary<string, object>(StringComparer.OrdinalIgnoreCase);
        var exportedTextureLookupKeys = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var texKeyByLookupKey = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);

        string RegisterTexture(UTexture texObj, string? samplerSource = null)
        {
            var pkgPath = GetPakPackagePath(texObj);
            var lookupKey = !string.IsNullOrWhiteSpace(texObj.GetPathName()) ? texObj.GetPathName()! : (!string.IsNullOrWhiteSpace(pkgPath) ? $"{pkgPath}:{texObj.Name}" : texObj.Name);
            if (!texKeyByLookupKey.TryGetValue(lookupKey, out var texKey))
            {
                if (sharedTex is not null)
                {
                    texKey = sharedTex.ResolveOrReserveKey(lookupKey, texObj.Name);
                }
                else
                {
                    var baseKey = SanitizeName(texObj.Name);
                    texKey = baseKey;
                    if (exportedTextures.ContainsKey(texKey) &&
                        (!exportedTextureLookupKeys.TryGetValue(texKey, out var existingLookup) ||
                         !string.Equals(existingLookup, lookupKey, StringComparison.OrdinalIgnoreCase)))
                    {
                        texKey = $"{baseKey}__{ShortHash6(lookupKey)}";
                    }
                }
                texKeyByLookupKey[lookupKey] = texKey;
            }

            if (!exportedTextures.ContainsKey(texKey))
            {
                if (sharedTex is not null &&
                    sharedTex.ByLookupKey.TryGetValue(lookupKey, out var cached) &&
                    File.Exists(cached.PngPath))
                {
                    var typedJsonPath = cached.TexJsonPath;
                    // If this texture was first saved as a plain PNG (e.g. Niagara sprite, TexJsonPath == null) and is now
                    // referenced by a material, write any cube/volume/atlas metadata once and store "" when none applies.
                    if (typedJsonPath is null)
                    {
                        var meta = BuildTextureMetadataEntry(texKey, texObj, pkgPath, cached.PngPath, samplerSource, out typedJsonPath, skipTypedWrite: false);
                        sharedTex.ByLookupKey[lookupKey] = (texKey, cached.PngPath, typedJsonPath ?? "");
                        exportedTextures[texKey] = cached.PngPath;
                        exportedTexturePaths[texKey] = pkgPath;
                        exportedTextureLookupKeys[texKey] = lookupKey;
                        exportedTextureMetadata[texKey] = meta;
                    }
                    else
                    {
                        exportedTextures[texKey] = cached.PngPath;
                        exportedTexturePaths[texKey] = pkgPath;
                        exportedTextureLookupKeys[texKey] = lookupKey;
                        exportedTextureMetadata[texKey] = BuildTextureMetadataEntry(texKey, texObj, pkgPath, cached.PngPath, samplerSource, out _, skipTypedWrite: true, cachedTexJsonPath: typedJsonPath);
                    }
                }
                else if (IsRenderTargetObject(texObj))
                {
                    var rtDir = Path.Combine(texDir, $"{SanitizeName(texKey)}_rt");
                    var rtJsonPath = WriteRenderTargetFiles(texObj, rtDir, texKey);
                    var meta = BuildTextureMetadataEntry(texKey, texObj, pkgPath, rtJsonPath, samplerSource, out _, skipTypedWrite: true, cachedTexJsonPath: rtJsonPath);
                    if (sharedTex is not null)
                    {
                        sharedTex.ByLookupKey[lookupKey] = (texKey, rtJsonPath, rtJsonPath);
                    }
                    exportedTextures[texKey] = rtJsonPath;
                    exportedTexturePaths[texKey] = pkgPath;
                    exportedTextureLookupKeys[texKey] = lookupKey;
                    exportedTextureMetadata[texKey] = meta;
                }
                else if (TrySaveTexturePng(texObj, texDir, texKey) is { } pngPath)
                {
                    var meta = BuildTextureMetadataEntry(texKey, texObj, pkgPath, pngPath, samplerSource, out var writtenTypedJsonPath, skipTypedWrite: false);
                    if (sharedTex is not null)
                    {
                        sharedTex.ByLookupKey[lookupKey] = (texKey, pngPath, writtenTypedJsonPath ?? "");
                    }
                    exportedTextures[texKey] = pngPath;
                    exportedTexturePaths[texKey] = pkgPath;
                    exportedTextureLookupKeys[texKey] = lookupKey;
                    exportedTextureMetadata[texKey] = meta;
                }
            }
            return texKey;
        }

        foreach (var node in graph.Nodes)
        {
            if (node.PreviewTexture is { } tex)
                RegisterTexture(tex);
        }

        var graphNodes = new List<object>(graph.Nodes.Count);
        var graphLinks = new List<object>();

        foreach (var node in graph.Nodes)
        {
            var props = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var (k, v) in node.ExpressionProperties)
                props[k] = v;

            graphNodes.Add(new
            {
                node.NodeName,
                node.ExpressionClass,
                node.Title,
                node.PosX,
                node.PosY,
                TextureName = node.PreviewTexture?.Name,
                Properties = props
            });

            foreach (var inPin in node.InputPins)
            {
                foreach (var (srcNode, srcPin) in inPin.LinkedTo)
                {
                    graphLinks.Add(new
                    {
                        FromNode = srcNode.NodeName,
                        FromPin = srcPin.PinName,
                        ToNode = node.NodeName,
                        ToPin = inPin.PinName
                    });
                }
            }
        }

        if (graph.RootNode is not null)
        {
            foreach (var inPin in graph.RootNode.InputPins)
            {
                foreach (var (srcNode, srcPin) in inPin.LinkedTo)
                {
                    graphLinks.Add(new
                    {
                        FromNode = srcNode.NodeName,
                        FromPin = srcPin.PinName,
                        ToNode = "Root",
                        ToPin = inPin.PinName
                    });
                }
            }
        }

        var pixelShaderAsm = string.Empty;
        var vertexShaderAsm = string.Empty;
        var distortionShaderAsm = string.Empty;
        var distMaterialCbSlot = -1;
        var distViewCbSlot = -1;
        var distTextureSlots = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var distTextureParamNames = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var scalarParams = new Dictionary<string, float>(StringComparer.OrdinalIgnoreCase);
        var vectorParams = new Dictionary<string, float[]>(StringComparer.OrdinalIgnoreCase);
        var orderedScalarParams = new List<object>();
        var orderedVectorParams = new List<object>();
        var cbVectorCount = 0;
        var psMaterialCbSlot = -1;
        var psViewCbSlot = -1;
        var psMpcCbSlot = -1;
        var vsMaterialCbSlot = -1;
        var vsViewCbSlot = -1;
        var vsMpcCbSlot = -1;
        var psMpcCbSlots = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        var vsMpcCbSlots = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
        var psVertexFactory = string.Empty;
        var psTextureSlots = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var vsTextureSlots = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var psTextureParamNames = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var vsTextureParamNames = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var psTextureSamplerSources = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var vsTextureSamplerSources = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var distTextureSamplerSources = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        IReadOnlyList<object> psInputSignature = [];
        IReadOnlyList<object> psOutputSignature = [];
        IReadOnlyList<object> vsInputSignature = [];
        IReadOnlyList<object> vsOutputSignature = [];
        IReadOnlyList<object> distInputSignature = [];
        IReadOnlyList<object> distOutputSignature = [];
        var evaluatedCbSlots = new List<float[]>();
        var cbSlotParamNames = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        IReadOnlyList<NativeMaterialUniforms.PreshaderSlotAst> preshaderSlotAsts = [];
        var parameterCollections = new List<object>();
        var psLooseTextureRegs = new List<string>();
        var psShaderType = string.Empty;
        try
        {
            var shaderSets = matAsset.GetNativeShaders(validateOnDevice: false);
            // Always prefer desktop PCD3D_SM5 over ES3_1 mobile DXBC (UE 5.7/5.8 cook ES3_1 before SM5 in shaderSets!)
            static int ShaderSetPlatformRank(NativeMaterialShaders s)
            {
                var plat = s.Platform ?? string.Empty;
                var isMobile = plat.Contains("ES3", StringComparison.OrdinalIgnoreCase) || plat.Contains("Mobile", StringComparison.OrdinalIgnoreCase);
                var isSm5 = plat.Contains("SM5", StringComparison.OrdinalIgnoreCase);
                var hasDxbc = s.Shaders.Any(sh => sh.Container is { Kind: ENativeBytecodeKind.Dxbc } && sh.Bytecode.Length > 0);
                var hasUni = s.UniformSet is not null || s.LegacyUniforms is not null;
                if (hasUni && hasDxbc && isSm5 && !isMobile) return 0;
                if (hasUni && hasDxbc && !isMobile) return 1;
                if (hasDxbc && isSm5 && !isMobile) return 2;
                if (hasUni && hasDxbc) return 3;
                if (hasDxbc) return 4;
                if (hasUni && s.Shaders.Count > 0 && !isMobile) return 5;
                if (hasUni && s.Shaders.Count > 0) return 6;
                return s.Shaders.Count > 0 ? 7 : 8;
            }
            var orderedShaderSets = shaderSets.OrderBy(ShaderSetPlatformRank).ToList();
            var primarySet = orderedShaderSets.FirstOrDefault();
            // Non-surface domains are compiled into their own (non base pass) pixel shaders: pick that one so the translator sees
            // the real output layout (post process / UI: emissive+opacity, light function: greyscale, volume: VBufferA/B).
            var domainName = matAsset.MaterialDomain.ToString();
            string[] domainPs = domainName switch
            {
                _ when domainName.Contains("PostProcess", StringComparison.OrdinalIgnoreCase) => ["FPostProcessMaterialPS"],
                _ when domainName.Contains("LightFunction", StringComparison.OrdinalIgnoreCase) => ["FLightFunctionPS"],
                _ when domainName.Contains("Volume", StringComparison.OrdinalIgnoreCase) => ["TVoxelizeVolumePS<VMode_Object_Box>", "TVoxelizeVolumePS"],
                _ when domainName.EndsWith("UI", StringComparison.OrdinalIgnoreCase) => ["TSlateMaterialShaderPSDefault", "TSlateMaterialShaderPSCustom", "TSlateMaterialShaderPS"],
                _ when domainName.Contains("DeferredDecal", StringComparison.OrdinalIgnoreCase) => ["FDeferredDecalPS"],
                _ => []
            };
            NativeShaderEntry? domainShader = null;
            foreach (var pref in domainPs)
            {
                foreach (var set in orderedShaderSets)
                {
                    domainShader = set.Shaders.FirstOrDefault(sh =>
                        sh.Container is { Kind: ENativeBytecodeKind.Dxbc } &&
                        sh.ShaderType.StartsWith(pref, StringComparison.Ordinal) &&
                        sh.Bytecode.Length > 0);
                    if (domainShader is not null)
                    {
                        primarySet = set;
                        break;
                    }
                }
                if (domainShader is not null) break;
            }
            if (primarySet is not null)
            {
                // Prefer DXBC Niagara VF pixel shader when present so ParticleColor & DynamicParameter aren't constant-folded away
                static bool IsDxbcShader(NativeShaderEntry s) =>
                    s.Container is { Kind: ENativeBytecodeKind.Dxbc } && s.Code is not null && s.Bytecode.Length > 0;

                static int BasePassPolicyRank(string st) =>
                    st.Contains("FNoLightMapPolicy", StringComparison.OrdinalIgnoreCase) && !st.Contains("Simple", StringComparison.OrdinalIgnoreCase) ? 0
                    : !st.Contains("Simple", StringComparison.OrdinalIgnoreCase) ? 1
                    : st.Contains("SimpleNoLightmap", StringComparison.OrdinalIgnoreCase) ? 2
                    : 3;

                NativeShaderEntry? rvtWriterPs = null;
                if (domainShader is null && (primarySet.UniformSet?.VTStacks is { Length: > 0 }))
                {
                    var hasRvtOut = false;
                    var checkRoot = matAsset.RootMaterial() ?? matAsset.CookedMaterial;
                    if (checkRoot is not null)
                    {
                        var ced = (checkRoot as UMaterialInterface)?.CachedExpressionData
                                  ?? checkRoot.GetOrDefault<CUE4Parse.UE4.Assets.Objects.FStructFallback?>("CachedExpressionData");
                        if (ced is not null)
                            hasRvtOut = ced.GetOrDefault("bHasRuntimeVirtualTextureOutput", false);
                    }
                    if (hasRvtOut)
                    {
                        rvtWriterPs = primarySet.Shaders.FirstOrDefault(s =>
                                          IsDxbcShader(s) &&
                                          s.ShaderType.Equals("TVirtualTexturePSBaseColorNormalSpecular", StringComparison.OrdinalIgnoreCase) &&
                                          s.VertexFactory.Contains("FLocalVertexFactory", StringComparison.OrdinalIgnoreCase))
                                      ?? primarySet.Shaders.FirstOrDefault(s =>
                                          IsDxbcShader(s) &&
                                          s.ShaderType.Equals("TVirtualTexturePSBaseColorNormalSpecular", StringComparison.OrdinalIgnoreCase));
                    }
                }

                static bool IsInlineShadowOrFom(NativeShaderEntry s)
                {
                    if (s.Code is null || s.Bytecode.Length == 0) return false;
                    var asm = s.Disassembly ??= D3D11NativeShaderDevice.Disassemble(s) ?? string.Empty;
                    if (s.Stage == ENativeShaderStage.Pixel)
                        return asm.Contains("6.283185, 12.566371, 18.849556", StringComparison.Ordinal);
                    if (s.Stage == ENativeShaderStage.Vertex)
                        return asm.Contains("dcl_output o0.x\n", StringComparison.Ordinal) ||
                               asm.Contains("dcl_output o0.x\r\n", StringComparison.Ordinal);
                    return false;
                }

                var isInlineZlib = string.Equals(primarySet.Source, "inline-zlib-uexp", StringComparison.OrdinalIgnoreCase);
                var ps = domainShader ?? rvtWriterPs ?? primarySet.Shaders.Where(s =>
                             IsDxbcShader(s) &&
                             s.ShaderType.Contains("BasePassPS", StringComparison.OrdinalIgnoreCase) &&
                             (s.VertexFactory.Contains("NiagaraMesh", StringComparison.OrdinalIgnoreCase) ||
                              s.VertexFactory.Contains("NiagaraSprite", StringComparison.OrdinalIgnoreCase) ||
                              s.VertexFactory.Contains("NiagaraRibbon", StringComparison.OrdinalIgnoreCase)))
                             .OrderBy(s => BasePassPolicyRank(s.ShaderType)).FirstOrDefault()
                         ?? primarySet.Shaders.Where(s =>
                             IsDxbcShader(s) &&
                             s.ShaderType.Contains("BasePassPS", StringComparison.OrdinalIgnoreCase) &&
                             s.VertexFactory.Contains("FLocalVertexFactory", StringComparison.OrdinalIgnoreCase) &&
                             (!isInlineZlib || !IsInlineShadowOrFom(s)))
                             .OrderBy(s => BasePassPolicyRank(s.ShaderType)).FirstOrDefault()
                         ?? primarySet.Shaders.Where(s => IsDxbcShader(s) && s.ShaderType.Contains("BasePassPS", StringComparison.OrdinalIgnoreCase) &&
                             (!isInlineZlib || !IsInlineShadowOrFom(s)))
                             .OrderBy(s => BasePassPolicyRank(s.ShaderType)).FirstOrDefault()
                         ?? primarySet.Shaders.Where(s => IsDxbcShader(s) && s.ShaderType.Contains("BasePassPS", StringComparison.OrdinalIgnoreCase))
                             .OrderBy(s => BasePassPolicyRank(s.ShaderType)).FirstOrDefault()
                         ?? primarySet.Shaders.FirstOrDefault(s =>
                             IsDxbcShader(s) && s.Stage == ENativeShaderStage.Pixel &&
                             !s.ShaderType.Contains("HitProxy", StringComparison.OrdinalIgnoreCase) &&
                             !s.ShaderType.Contains("ShadowDepth", StringComparison.OrdinalIgnoreCase) &&
                             !s.ShaderType.Contains("DepthOnly", StringComparison.OrdinalIgnoreCase) &&
                             !s.ShaderType.Contains("Velocity", StringComparison.OrdinalIgnoreCase) &&
                             !s.ShaderType.Contains("Debug", StringComparison.OrdinalIgnoreCase))
                         ?? primarySet.Shaders.FirstOrDefault(s => IsDxbcShader(s) && s.Stage == ENativeShaderStage.Pixel)
                         ?? primarySet.Shaders.FirstOrDefault(s => s.ShaderType.Contains("BasePassPS", StringComparison.OrdinalIgnoreCase))
                         ?? primarySet.Shaders.FirstOrDefault(s => s.ShaderType.Contains("PS", StringComparison.Ordinal));

                var (matResources, _) = matAsset.ResolveNativeMaterialResourceLayout(primarySet);
                var resourceParamNames = new string?[matResources.Length];
                var resourceSamplerSources = new string?[matResources.Length];
                if (primarySet.UniformSet is { } texUniforms)
                {
                    var texParams = texUniforms.UniformTextureParameters ?? [];
                    var virtualTypeIndex = texParams.Length switch
                    {
                        >= 6 => texParams.Length - 1,
                        5 => 4,
                        _ => -1
                    };
                    var pSlot = 0;
                    void RecordTexParamInfo(string? pName, string? samplerSrc)
                    {
                        if (pSlot < resourceParamNames.Length)
                        {
                            if (!string.IsNullOrWhiteSpace(pName) && pName != "None")
                                resourceParamNames[pSlot] = pName;
                            if (!string.IsNullOrWhiteSpace(samplerSrc))
                                resourceSamplerSources[pSlot] = samplerSrc;
                        }
                        pSlot += 2;
                    }
                    var nonVirtualCount = virtualTypeIndex >= 0 ? virtualTypeIndex : texParams.Length;
                    for (var typeIdx = 0; typeIdx < nonVirtualCount; typeIdx++)
                    {
                        foreach (var param in texParams[typeIdx] ?? [])
                            RecordTexParamInfo(param.ParameterInfo?.Name.Text ?? param.ParameterName, param.SamplerSource.ToString());
                    }
                    foreach (var _ in texUniforms.UniformExternalTextureParameters ?? [])
                        RecordTexParamInfo(null, null);
                    foreach (var stack in texUniforms.VTStacks ?? [])
                    {
                        pSlot++;
                        if (stack.NumLayers > 4) pSlot++;
                        pSlot++;
                    }
                    if (virtualTypeIndex >= 0 && virtualTypeIndex < texParams.Length)
                    {
                        foreach (var vtParam in texParams[virtualTypeIndex] ?? [])
                            RecordTexParamInfo(vtParam.ParameterInfo?.Name.Text ?? vtParam.ParameterName, vtParam.SamplerSource.ToString());
                    }
                    pSlot += 2;
                    if (pSlot != resourceParamNames.Length && texUniforms.UniformBufferLayoutInitializer?.Resources is { } layoutResources)
                    {
                        var allTex = texParams.SelectMany(x => x ?? []).ToList();
                        var nextAll = 0;
                        for (var ri = 0; ri < Math.Min(layoutResources.Length, resourceParamNames.Length); ri++)
                        {
                            var mt = layoutResources[ri].MemberType.ToString();
                            var mtByte = (byte)layoutResources[ri].MemberType;
                            if (mt.Contains("TEXTURE", StringComparison.OrdinalIgnoreCase) ||
                                mt.Contains("SRV", StringComparison.OrdinalIgnoreCase) ||
                                mtByte is 5 or 6)
                            {
                                if (nextAll < allTex.Count)
                                {
                                    var p = allTex[nextAll++];
                                    if (resourceParamNames[ri] is null)
                                    {
                                        var pName = p.ParameterInfo?.Name.Text ?? p.ParameterName;
                                        if (!string.IsNullOrWhiteSpace(pName) && pName != "None")
                                            resourceParamNames[ri] = pName;
                                    }
                                    resourceSamplerSources[ri] ??= p.SamplerSource.ToString();
                                }
                            }
                        }
                    }
                }
                else if (primarySet.LegacyUniforms is { } legacyTexUniforms)
                {
                    var (_, _, lNames) = legacyTexUniforms.ResolveResourceLayout(_ => null, (_, _, _, _) => null);
                    for (var li = 0; li < Math.Min(lNames.Length, resourceParamNames.Length); li++)
                        resourceParamNames[li] = lNames[li];
                }

                if (ps is { Code: not null, Bytecode.Length: > 0 })
                {
                    psVertexFactory = ps.VertexFactory ?? string.Empty;
                    psShaderType = ps.ShaderType;
                    (psInputSignature, psOutputSignature) = ExtractDxbcSignatures(ps.Code);
                    pixelShaderAsm = ps.Disassembly ??= D3D11NativeShaderDevice.Disassemble(ps) ?? string.Empty;
                    if (!string.IsNullOrWhiteSpace(pixelShaderAsm))
                        File.WriteAllText(Path.Combine(outDir, "pixel_shader.asm"), pixelShaderAsm);

                    if (ps.Container is { } psContainer)
                    {
                        var psInfo = UnrealD3D11ShaderInfo.Parse(ps.Code, psContainer);
                        for (var ui = 0; ui < psInfo.UniformBufferNames.Count; ui++)
                        {
                            var uName = psInfo.UniformBufferNames[ui];
                            if (uName.Equals("View", StringComparison.OrdinalIgnoreCase))
                                psViewCbSlot = ui;
                            else if (uName.Equals("Material", StringComparison.OrdinalIgnoreCase))
                                psMaterialCbSlot = ui;
                            else if (uName.StartsWith("MaterialCollection", StringComparison.OrdinalIgnoreCase))
                            {
                                var suffix = uName.Substring("MaterialCollection".Length);
                                var mpcIdx = int.TryParse(suffix, out var parsedIdx) ? parsedIdx : 0;
                                psMpcCbSlots[$"cb{ui}"] = mpcIdx;
                                if (psMpcCbSlot < 0) psMpcCbSlot = ui;
                            }
                        }
                        // Texture registers that no uniform buffer claims are loose shader parameters (e.g. PostProcessInput_0_Texture)
                        var boundRegs = new HashSet<int>(psInfo.Textures.Select(e => e.Register).Concat(psInfo.ShaderResourceViews.Select(e => e.Register)));
                        foreach (System.Text.RegularExpressions.Match dm in Regex.Matches(pixelShaderAsm, @"dcl_resource_texture\w*\s*\([^)]*\)\s*t(\d+)"))
                        {
                            if (int.TryParse(dm.Groups[1].Value, out var treg) && !boundRegs.Contains(treg))
                                psLooseTextureRegs.Add($"t{treg}");
                        }
                        foreach (var texEntry in psInfo.Textures.Concat(psInfo.ShaderResourceViews))
                        {
                            var regKey = $"t{texEntry.Register}";
                            if (psTextureSlots.ContainsKey(regKey)) continue;
                            if (texEntry.UniformBuffer >= 0 && texEntry.UniformBuffer < psInfo.UniformBufferNames.Count &&
                                psInfo.UniformBufferNames[texEntry.UniformBuffer].Equals("Material", StringComparison.OrdinalIgnoreCase) &&
                                texEntry.Resource >= 0 && texEntry.Resource < matResources.Length &&
                                matResources[texEntry.Resource] is { } texObj)
                            {
                                var samplerSrc = resourceSamplerSources[texEntry.Resource];
                                var texKey = RegisterTexture(texObj, samplerSrc);
                                psTextureSlots[regKey] = texKey;
                                if (resourceParamNames[texEntry.Resource] is { Length: > 0 } pName)
                                    psTextureParamNames[regKey] = pName;
                                if (!string.IsNullOrWhiteSpace(samplerSrc))
                                    psTextureSamplerSources[regKey] = samplerSrc;
                            }
                        }
                    }
                }

                // Export Distortion pass PS when present across any shader set (Translucent Refraction materials)
                var distPs = shaderSets.SelectMany(set => set.Shaders).FirstOrDefault(s =>
                    s.Container is { Kind: ENativeBytecodeKind.Dxbc } &&
                    s.Stage == ENativeShaderStage.Pixel &&
                    s.ShaderType.Contains("Distortion", StringComparison.OrdinalIgnoreCase) &&
                    s.Code is not null && s.Bytecode.Length > 0);
                if (distPs is not null)
                {
                    (distInputSignature, distOutputSignature) = ExtractDxbcSignatures(distPs.Code);
                    distortionShaderAsm = distPs.Disassembly ??= D3D11NativeShaderDevice.Disassemble(distPs) ?? string.Empty;
                    if (!string.IsNullOrWhiteSpace(distortionShaderAsm))
                        File.WriteAllText(Path.Combine(outDir, "distortion_shader.asm"), distortionShaderAsm);
                    if (distPs.Container is { } distContainer)
                    {
                        var distInfo = UnrealD3D11ShaderInfo.Parse(distPs.Code, distContainer);
                        for (var ui = 0; ui < distInfo.UniformBufferNames.Count; ui++)
                        {
                            var uName = distInfo.UniformBufferNames[ui];
                            if (uName.Equals("View", StringComparison.OrdinalIgnoreCase)) distViewCbSlot = ui;
                            else if (uName.Equals("Material", StringComparison.OrdinalIgnoreCase)) distMaterialCbSlot = ui;
                        }
                        foreach (var texEntry in distInfo.Textures)
                        {
                            if (texEntry.UniformBuffer >= 0 && texEntry.UniformBuffer < distInfo.UniformBufferNames.Count &&
                                distInfo.UniformBufferNames[texEntry.UniformBuffer].Equals("Material", StringComparison.OrdinalIgnoreCase) &&
                                texEntry.Resource >= 0 && texEntry.Resource < matResources.Length &&
                                matResources[texEntry.Resource] is { } texObj)
                            {
                                var regKey = $"t{texEntry.Register}";
                                var samplerSrc = resourceSamplerSources[texEntry.Resource];
                                var texKey = RegisterTexture(texObj, samplerSrc);
                                distTextureSlots[regKey] = texKey;
                                if (resourceParamNames[texEntry.Resource] is { Length: > 0 } pName)
                                    distTextureParamNames[regKey] = pName;
                                if (!string.IsNullOrWhiteSpace(samplerSrc))
                                    distTextureSamplerSources[regKey] = samplerSrc;
                            }
                        }
                    }
                }

                // Prefer a DXBC TBasePassVS (FLocalVertexFactory preferred) that binds Material uniform buffer (has WPO)
                NativeShaderEntry? vs = null;
                UnrealD3D11ShaderInfo? bestVsInfo = null;
                Dictionary<string, int> bestVsMpcSlots = new(StringComparer.OrdinalIgnoreCase);
                var bestVsScore = int.MinValue;
                foreach (var candVs in primarySet.Shaders.Where(s =>
                             s.Stage == ENativeShaderStage.Vertex &&
                             s.Code is not null &&
                             s.Bytecode is { Length: > 0 } &&
                             s.Container is { Kind: ENativeBytecodeKind.Dxbc }))
                {
                    var vInfo = UnrealD3D11ShaderInfo.Parse(candVs.Code!, candVs.Container!.Value);
                    var ubNames = vInfo.UniformBufferNames.ToList();
                    var matSlot = ubNames.FindIndex(n => n.Equals("Material", StringComparison.OrdinalIgnoreCase));
                    var viewSlot = ubNames.FindIndex(n => n.Equals("View", StringComparison.OrdinalIgnoreCase));
                    var mpcSlot = ubNames.FindIndex(n => n.StartsWith("MaterialCollection", StringComparison.OrdinalIgnoreCase));
                    var candMpcSlots = new Dictionary<string, int>(StringComparer.OrdinalIgnoreCase);
                    for (var ui = 0; ui < ubNames.Count; ui++)
                    {
                        if (ubNames[ui].StartsWith("MaterialCollection", StringComparison.OrdinalIgnoreCase))
                        {
                            var suffix = ubNames[ui].Substring("MaterialCollection".Length);
                            candMpcSlots[$"cb{ui}"] = int.TryParse(suffix, out var parsedIdx) ? parsedIdx : 0;
                        }
                    }

                    var score = 0;
                    if (matSlot >= 0) score += 100;
                    if (candVs.ShaderType.Contains("TBasePassVS", StringComparison.OrdinalIgnoreCase)) score += 40;
                    if (candVs.VertexFactory.Contains("FLocalVertexFactory", StringComparison.OrdinalIgnoreCase)) score += 20;
                    if (!candVs.VertexFactory.Contains("Particle", StringComparison.OrdinalIgnoreCase) &&
                        !candVs.VertexFactory.Contains("Niagara", StringComparison.OrdinalIgnoreCase))
                        score += 5;
                    if (isInlineZlib)
                    {
                        var vAsm = candVs.Disassembly ??= D3D11NativeShaderDevice.Disassemble(candVs) ?? string.Empty;
                        if (vAsm.Contains("dcl_output o0.x\n", StringComparison.Ordinal) ||
                            vAsm.Contains("dcl_output o0.x\r\n", StringComparison.Ordinal))
                            score -= 60; // TShadowDepthVS
                        if (vAsm.Contains("dcl_resource_buffer", StringComparison.Ordinal) &&
                            vAsm.Contains("vertex_id", StringComparison.Ordinal) &&
                            vAsm.Contains("dcl_input v4.", StringComparison.Ordinal))
                            score -= 30; // FParticleSpriteVertexFactory
                    }

                    if (score > bestVsScore)
                    {
                        bestVsScore = score;
                        vs = candVs;
                        bestVsInfo = vInfo;
                        vsMaterialCbSlot = matSlot;
                        vsViewCbSlot = viewSlot;
                        vsMpcCbSlot = mpcSlot;
                        bestVsMpcSlots = candMpcSlots;
                    }
                }
                vsMpcCbSlots = bestVsMpcSlots;
                if (vs is { Code: not null, Bytecode.Length: > 0 })
                {
                    (vsInputSignature, vsOutputSignature) = ExtractDxbcSignatures(vs.Code);
                    if (bestVsInfo is not null)
                    {
                        foreach (var texEntry in bestVsInfo.Textures)
                        {
                            if (texEntry.UniformBuffer >= 0 && texEntry.UniformBuffer < bestVsInfo.UniformBufferNames.Count &&
                                bestVsInfo.UniformBufferNames[texEntry.UniformBuffer].Equals("Material", StringComparison.OrdinalIgnoreCase) &&
                                texEntry.Resource >= 0 && texEntry.Resource < matResources.Length &&
                                matResources[texEntry.Resource] is { } texObj)
                            {
                                var regKey = $"t{texEntry.Register}";
                                var samplerSrc = resourceSamplerSources[texEntry.Resource];
                                var texKey = RegisterTexture(texObj, samplerSrc);
                                vsTextureSlots[regKey] = texKey;
                                if (resourceParamNames[texEntry.Resource] is { Length: > 0 } pName)
                                    vsTextureParamNames[regKey] = pName;
                                if (!string.IsNullOrWhiteSpace(samplerSrc))
                                    vsTextureSamplerSources[regKey] = samplerSrc;
                            }
                        }
                    }
                    vertexShaderAsm = vs.Disassembly ??= D3D11NativeShaderDevice.Disassemble(vs) ?? string.Empty;
                    if (!string.IsNullOrWhiteSpace(vertexShaderAsm))
                        File.WriteAllText(Path.Combine(outDir, "vertex_shader.asm"), vertexShaderAsm);
                }

                // Export exact evaluated Material constant buffer float4 slots (cbMat[0..N]) & per-slot parameter ASTs
                var cbSourceMat = forceAsVariantRoot ? propsSource : matAsset;
                if (cbSourceMat.BuildNativeMaterialBuffer(primarySet, includeMiOverrides: !forceAsVariantRoot) is { Constants.Length: >= 16 } evalBuf)
                {
                    var slotCount = evalBuf.Constants.Length / 16;
                    for (var si = 0; si < slotCount; si++)
                    {
                        var off = si * 16;
                        evaluatedCbSlots.Add(new[]
                        {
                            BitConverter.ToSingle(evalBuf.Constants, off + 0),
                            BitConverter.ToSingle(evalBuf.Constants, off + 4),
                            BitConverter.ToSingle(evalBuf.Constants, off + 8),
                            BitConverter.ToSingle(evalBuf.Constants, off + 12)
                        });
                    }

                    preshaderSlotAsts = evalBuf.SlotAsts ?? [];

                    const string compChars = "xyzw";
                    foreach (var slotAst in preshaderSlotAsts)
                    {
                        var rootNode = slotAst.Root;
                        if (rootNode.Op == "VectorParam" && !string.IsNullOrWhiteSpace(rootNode.ParamName))
                        {
                            cbSlotParamNames.TryAdd($"{slotAst.SlotIndex}", rootNode.ParamName);
                            for (var ci = 0; ci < 4; ci++)
                                cbSlotParamNames.TryAdd($"{slotAst.SlotIndex}.{compChars[ci]}", rootNode.ParamName);
                        }
                        else if (rootNode.Op == "ScalarParam" && !string.IsNullOrWhiteSpace(rootNode.ParamName))
                        {
                            var compChar = compChars[Math.Clamp(slotAst.ComponentOffset, 0, 3)];
                            cbSlotParamNames.TryAdd($"{slotAst.SlotIndex}.{compChar}", rootNode.ParamName);
                        }
                        else if (rootNode.Op == "Swizzle" &&
                                 rootNode.SwizzleCount == 1 &&
                                 rootNode.SwizzleIndices is { Length: >= 1 } swIdx &&
                                 swIdx[0] == 3 &&
                                 rootNode.Args is { Count: >= 1 } args &&
                                 string.Equals(args[0].ParamName, "SelectionColor", StringComparison.OrdinalIgnoreCase))
                        {
                            var compChar = compChars[Math.Clamp(slotAst.ComponentOffset, 0, 3)];
                            cbSlotParamNames.TryAdd($"{slotAst.SlotIndex}.{compChar}", "SelectionColor.a");
                        }
                    }
                }

                // Export referenced MaterialParameterCollections (MPC) ordered by shader ParameterCollections GUIDs
                var mpcInfos = new List<CUE4Parse.UE4.Assets.Objects.FStructFallback>();
                for (var node = matAsset; node != null; node = node.Parent)
                {
                    var c = (node.CookedMaterial as UMaterialInterface)?.CachedExpressionData
                            ?? node.CookedMaterial?.GetOrDefault<CUE4Parse.UE4.Assets.Objects.FStructFallback?>("CachedExpressionData");
                    if (c?.GetOrDefault<CUE4Parse.UE4.Assets.Objects.FStructFallback[]>("ParameterCollectionInfos") is { Length: > 0 } found)
                        mpcInfos.AddRange(found);
                }
                if (mpcInfos.Count == 0 && matAsset.RootMaterial() is { } rootMpcMat)
                {
                    var c = rootMpcMat.CachedExpressionData
                            ?? rootMpcMat.GetOrDefault<CUE4Parse.UE4.Assets.Objects.FStructFallback?>("CachedExpressionData");
                    if (c?.GetOrDefault<CUE4Parse.UE4.Assets.Objects.FStructFallback[]>("ParameterCollectionInfos") is { Length: > 0 } found)
                        mpcInfos.AddRange(found);
                }
                var orderedMpcInfos = new List<CUE4Parse.UE4.Assets.Objects.FStructFallback>();
                var mpcGuids = primarySet.UniformSet?.ParameterCollections ?? (primarySet.LegacyUniforms?.ParameterCollections.ToArray() ?? []);
                for (var gi = 0; gi < mpcGuids.Length; gi++)
                {
                    var matched = mpcInfos.FirstOrDefault(x => x.GetOrDefault<CUE4Parse.UE4.Objects.Core.Misc.FGuid>("StateId").Equals(mpcGuids[gi]))
                                  ?? (gi < mpcInfos.Count ? mpcInfos[gi] : null);
                    if (matched is not null)
                        orderedMpcInfos.Add(matched);
                }
                foreach (var info in mpcInfos)
                {
                    if (!orderedMpcInfos.Contains(info))
                        orderedMpcInfos.Add(info);
                }
                var exportedMpcNames = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                void WriteExportedMpc(UObject mpcObj)
                {
                    if (!exportedMpcNames.Add(mpcObj.Name)) return;
                    var mpcScalars = new List<object>();
                    foreach (var s in mpcObj.GetOrDefault<CUE4Parse.UE4.Assets.Objects.FStructFallback[]>("ScalarParameters") ?? [])
                    {
                        var pName = s.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FName>("ParameterName").Text;
                        var pVal = s.GetOrDefault<float>("DefaultValue");
                        var pId = s.GetOrDefault<CUE4Parse.UE4.Objects.Core.Misc.FGuid>("Id").ToString();
                        mpcScalars.Add(new { Name = pName, Value = pVal, Id = pId });
                    }
                    var mpcVectors = new List<object>();
                    foreach (var v in mpcObj.GetOrDefault<CUE4Parse.UE4.Assets.Objects.FStructFallback[]>("VectorParameters") ?? [])
                    {
                        var pName = v.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FName>("ParameterName").Text;
                        var pCol = v.GetOrDefault<CUE4Parse.UE4.Objects.Core.Math.FLinearColor>("DefaultValue");
                        var pId = v.GetOrDefault<CUE4Parse.UE4.Objects.Core.Misc.FGuid>("Id").ToString();
                        mpcVectors.Add(new { Name = pName, Value = new[] { pCol.R, pCol.G, pCol.B, pCol.A }, Id = pId });
                    }
                    var stateId = mpcObj.GetOrDefault<CUE4Parse.UE4.Objects.Core.Misc.FGuid>("StateId").ToString();
                    var mpcJsonPath = Path.Combine(outDir, SanitizeName(mpcObj.Name) + ".mpc.json");
                    var mpcPayload = new
                    {
                        Name = mpcObj.Name,
                        PackagePath = GetPakPackagePath(mpcObj),
                        StateId = stateId,
                        ScalarParameters = mpcScalars,
                        VectorParameters = mpcVectors
                    };
                    File.WriteAllText(mpcJsonPath, JsonSerializer.Serialize(mpcPayload, _jsonOpts));
                    parameterCollections.Add(new { Name = mpcObj.Name, MpcJson = mpcJsonPath });
                }
                foreach (var info in orderedMpcInfos)
                {
                    UObject? mpcObj = null;
                    if (info.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>("ParameterCollection") is { IsNull: false } idx)
                        idx.TryLoad<UObject>(out mpcObj);
                    if (mpcObj is null && matAsset.CookedMaterial?.Owner?.Provider is { } mpcProv)
                    {
                        if (info.TryGetValue(out CUE4Parse.UE4.Objects.UObject.FSoftObjectPath softMpc, "ParameterCollection") &&
                            !string.IsNullOrWhiteSpace(softMpc.AssetPathName.Text))
                        {
                            softMpc.TryLoad<UObject>(mpcProv, out mpcObj);
                        }
                    }
                    if (mpcObj is not null)
                        WriteExportedMpc(mpcObj);
                }
                // Fallback for UE 4.18–4.24 (no CachedExpressionData.ParameterCollectionInfos) and UE 5.x IoStore assets where
                // CachedExpressionData moved or omitted ParameterCollectionInfos: discover MPCs via package ImportMap.
                if (parameterCollections.Count == 0 || (mpcGuids.Length > 0 && parameterCollections.Count < mpcGuids.Length))
                {
                    var importedMpcs = new List<UObject>();
                    var seenPkgNames = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                    void ScanOwnerForMpcs(CUE4Parse.UE4.Assets.IPackage? owner)
                    {
                        if (owner is null || !seenPkgNames.Add(owner.Name)) return;
                        for (var ii = 0; ii < owner.ImportMapLength; ii++)
                        {
                            var pIdx = new CUE4Parse.UE4.Objects.UObject.FPackageIndex(owner, -ii - 1);
                            var cls = pIdx.ResolvedObject?.Class?.Name.Text;
                            if (cls is null || !cls.Equals("MaterialParameterCollection", StringComparison.OrdinalIgnoreCase)) continue;
                            if (pIdx.TryLoad<UObject>(out var mpcObj) && !exportedMpcNames.Contains(mpcObj.Name))
                                importedMpcs.Add(mpcObj);
                        }
                    }
                    for (var node = matAsset; node != null; node = node.Parent)
                        ScanOwnerForMpcs(node.CookedMaterial?.Owner);
                    if (matAsset.RootMaterial() is { } rootForMpc)
                        ScanOwnerForMpcs(rootForMpc.Owner);
                    if (mpcGuids.Length > 0)
                    {
                        foreach (var g in mpcGuids)
                        {
                            var match = importedMpcs.FirstOrDefault(m => m.GetOrDefault<CUE4Parse.UE4.Objects.Core.Misc.FGuid>("StateId").Equals(g));
                            if (match is not null) WriteExportedMpc(match);
                        }
                    }
                    foreach (var m in importedMpcs)
                        WriteExportedMpc(m);
                }

                if (primarySet.UniformSet is { } uniforms)
                {
                    cbVectorCount = Math.Max(evaluatedCbSlots.Count, uniforms.UniformVectorPreshaders.Length);
                    foreach (var sp in uniforms.UniformScalarParameters)
                    {
                        var name = sp.ParameterInfo?.Name.PlainText ?? sp.ParameterName;
                        if (!string.IsNullOrWhiteSpace(name) && name != "None")
                        {
                            var assoc = (sp.ParameterInfo?.Association ?? sp.ParameterInfoOld?.Association ?? EMaterialParameterAssociation.GlobalParameter).ToString();
                            var pIdx = sp.ParameterInfo?.Index ?? sp.ParameterInfoOld?.Index ?? -1;
                            scalarParams[name] = sp.DefaultValue;
                            orderedScalarParams.Add(new { Name = name, Association = assoc, Index = pIdx, Value = sp.DefaultValue });
                        }
                    }
                    foreach (var vp in uniforms.UniformVectorParameters)
                    {
                        var name = vp.ParameterInfo?.Name.PlainText ?? vp.ParameterName;
                        if (!string.IsNullOrWhiteSpace(name) && name != "None")
                        {
                            var assoc = (vp.ParameterInfo?.Association ?? vp.ParameterInfoOld?.Association ?? EMaterialParameterAssociation.GlobalParameter).ToString();
                            var pIdx = vp.ParameterInfo?.Index ?? vp.ParameterInfoOld?.Index ?? -1;
                            var rgba = new[] { vp.DefaultValue.R, vp.DefaultValue.G, vp.DefaultValue.B, vp.DefaultValue.A };
                            vectorParams[name] = rgba;
                            orderedVectorParams.Add(new { Name = name, Association = assoc, Index = pIdx, Value = rgba });
                        }
                    }
                    // UE 5.0+ stores scalars and vectors in UniformNumericParameters (UniformScalar/VectorParameters are empty)
                    foreach (var np in uniforms.UniformNumericParameters ?? [])
                    {
                        var name = np.ParameterInfo?.Name.PlainText;
                        if (string.IsNullOrWhiteSpace(name) || name == "None")
                            continue;
                        var assoc = np.ParameterInfo?.Association.ToString() ?? "GlobalParameter";
                        var pIdx = np.ParameterInfo?.Index ?? -1;
                        switch (np.ParameterType)
                        {
                            case EMaterialParameterType.Scalar when np.Value is float sf:
                                scalarParams[name] = sf;
                                orderedScalarParams.Add(new { Name = name, Association = assoc, Index = pIdx, Value = sf });
                                break;
                            case EMaterialParameterType.Vector when np.Value is CUE4Parse.UE4.Objects.Core.Math.FLinearColor lc:
                                var rgba = new[] { lc.R, lc.G, lc.B, lc.A };
                                vectorParams[name] = rgba;
                                orderedVectorParams.Add(new { Name = name, Association = assoc, Index = pIdx, Value = rgba });
                                break;
                            case EMaterialParameterType.DoubleVector when np.Value is CUE4Parse.UE4.Objects.Core.Math.FVector4 v4:
                                var drgba = new[] { (float) v4.X, (float) v4.Y, (float) v4.Z, (float) v4.W };
                                vectorParams[name] = drgba;
                                orderedVectorParams.Add(new { Name = name, Association = assoc, Index = pIdx, Value = drgba });
                                break;
                        }
                    }
                }
                else if (primarySet.LegacyUniforms is { } legacyUniforms)
                {
                    cbVectorCount = Math.Max(evaluatedCbSlots.Count, legacyUniforms.VectorExpressions.Count);
                    foreach (var (info, defVal) in legacyUniforms.ScalarParameters)
                    {
                        if (!string.IsNullOrWhiteSpace(info.Name) && info.Name != "None")
                        {
                            scalarParams[info.Name] = defVal;
                            orderedScalarParams.Add(new { Name = info.Name, Association = info.Association.ToString(), Index = info.Index, Value = defVal });
                        }
                    }
                    foreach (var (info, defVal) in legacyUniforms.VectorParameters)
                    {
                        if (!string.IsNullOrWhiteSpace(info.Name) && info.Name != "None")
                        {
                            var rgba = new[] { defVal.X, defVal.Y, defVal.Z, defVal.W };
                            vectorParams[info.Name] = rgba;
                            orderedVectorParams.Add(new { Name = info.Name, Association = info.Association.ToString(), Index = info.Index, Value = rgba });
                        }
                    }
                }
            }
        }
        catch { }

        // Static-Permutation Variant Parents:
        // If this MI alters static switches or base property overrides compared to its direct parent,
        // synthesize/reference a dedicated variant UMaterial parent (`Material_<Root>__Perm_<Key>`) compiled
        // from the active static-switch shader bytecode while preserving MI scalar/vector/texture overrides.
        string? parentMaterialJson = null;
        string? variantParentName = null;
        string? staticSwitchIndexJson = null;
        bool useStaticVariantParent = false;
        var effectivePermKey = variantPermKey ?? propsSource.GetEffectiveStaticPermutationKey();
        var instanceScalarOverrides = new Dictionary<string, float>(StringComparer.OrdinalIgnoreCase);
        var instanceVectorOverrides = new Dictionary<string, float[]>(StringComparer.OrdinalIgnoreCase);
        var instanceTextureOverrides = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var instanceScalarEntries = new List<object>();
        var instanceVectorEntries = new List<object>();
        var instanceTextureEntries = new List<object>();
        var staticSwitchParameters = propsSource.GetEffectiveStaticSwitches();

        var isActualMi = !forceAsVariantRoot &&
                         (matAsset.CookedMaterial is UMaterialInstance ||
                          (matAsset.CookedMaterial?.ExportType?.Contains("MaterialInstance", StringComparison.OrdinalIgnoreCase) ?? false));

        if (isActualMi && matAsset.CookedMaterial is UMaterialInstance)
        {
            // Static-switch handling:
            // Preserve each cooked permutation shader under Exports\_SharedMaterials\<Root>__sw<hash6>__<key>\ (zero _{n}),
            // and register root + variants in <Root>__sw_index.json so UE5 merges <= 16 distinct cooked permutations into
            // ONE parent UMaterial with real editable UMaterialExpressionStaticSwitchParameter nodes.
            // When > 16 distinct cooked variants exist, fall back cleanly to __sw<hash6> variant parents.
            var rootMatAsset = matAsset.RootMaterial() is { } rm ? new MaterialAsset(rm) : matAsset.Parent;
            var needsVariantParent = !string.IsNullOrEmpty(effectivePermKey) &&
                                     !string.IsNullOrEmpty(pixelShaderAsm) &&
                                     rootMatAsset is not null;
            if (needsVariantParent && rootMatAsset is not null)
            {
                var sanRootName = SanitizeName(rootMatAsset.Name);
                var varName = $"{sanRootName}__sw{ShortHash6(effectivePermKey)}";
                variantParentName = varName;
                var rootPkg = GetPakPackagePath(rootMatAsset.CookedMaterial, rootMatAsset.Name);
                var verTag = GetGlobalMaterialVersionTag(matAsset);
                var varCacheKey = $"{verTag}|{rootPkg}|{varName}";
                string? variantJsonPath = null;
                lock (GlobalMatCacheLock)
                {
                    if (_globalExportedMaterialCache.TryGetValue(varCacheKey, out var cachedVar) && File.Exists(cachedVar.JsonPath))
                        variantJsonPath = cachedVar.JsonPath;
                }
                if (variantJsonPath is null)
                {
                    var varDir = Path.Combine(ExportsDir, "_SharedMaterials", $"{varName}__{ShortHash6(varCacheKey)}");
                    Directory.CreateDirectory(varDir);
                    var (vpJson, vpT3d) = WriteMaterialFiles(
                        matAsset,
                        varDir,
                        visitedMaterials,
                        forceAsVariantRoot: true,
                        variantExportNameOverride: varName,
                        variantPermKey: effectivePermKey);
                    lock (GlobalMatCacheLock)
                    {
                        _globalExportedMaterialCache[varCacheKey] = (vpJson, vpT3d);
                    }
                    variantJsonPath = vpJson;
                }

                // Ensure the root UMaterial json also exists so the merged decision tree can include the default branch.
                string? rootJsonPath = null;
                if (TryGetSharedMaterialJson(rootMatAsset, out var existingRootJson, out _))
                {
                    rootJsonPath = existingRootJson;
                }
                else
                {
                    var rootCacheKey = $"{verTag}|{rootPkg}|{sanRootName}__root";
                    var rootDir = Path.Combine(ExportsDir, "_SharedMaterials", $"{sanRootName}__root__{ShortHash6(rootCacheKey)}");
                    Directory.CreateDirectory(rootDir);
                    var (rj, rt) = WriteMaterialFiles(rootMatAsset, rootDir, visitedMaterials, forceAsVariantRoot: true, variantExportNameOverride: sanRootName, variantPermKey: "");
                    lock (GlobalMatCacheLock)
                    {
                        _globalExportedMaterialCache[rootCacheKey] = (rj, rt);
                    }
                    rootJsonPath = rj;
                }

                var rootSwitches = rootMatAsset.GetEffectiveStaticSwitches();
                var (idxPath, varCount) = RegisterStaticSwitchIndex(
                    sanRootName, verTag, rootPkg, rootJsonPath, rootSwitches,
                    varName, effectivePermKey, variantJsonPath, staticSwitchParameters);
                if (varCount >= 2 && varCount <= 16 && !string.IsNullOrEmpty(rootJsonPath))
                {
                    staticSwitchIndexJson = idxPath;
                    parentMaterialJson = rootJsonPath;
                    variantParentName = null;
                    useStaticVariantParent = false;
                }
                else
                {
                    parentMaterialJson = variantJsonPath;
                    useStaticVariantParent = true;
                }
            }
            else if (matAsset.Parent is { } parentMat)
            {
                var parentKey = parentMat.CookedMaterial?.GetPathName() ?? parentMat.Name;
                if (TryGetSharedMaterialJson(parentMat, out var reusedParentJson, out _))
                {
                    parentMaterialJson = reusedParentJson;
                }
                else
                {
                    var parentRootDir = Directory.GetParent(outDir)?.FullName ?? outDir;
                    var parentDir = Path.Combine(parentRootDir, GetUniqueMaterialExportName(parentMat));
                    var expectedParentJson = Path.Combine(parentDir, "material.json");
                    if (visitedMaterials.Contains(parentKey))
                    {
                        parentMaterialJson = File.Exists(expectedParentJson) ? expectedParentJson : null;
                    }
                    else
                    {
                        var (pJson, _) = GetOrExportMaterialFiles(parentMat, parentRootDir, visitedMaterials);
                        parentMaterialJson = pJson;
                    }
                }
            }

            matAsset.GetDirectOverrideParametersWithInfo(
                flattenHierarchy: needsVariantParent,
                out var directScalars,
                out var directVectors,
                out var directTextures);

            foreach (var sp in directScalars)
            {
                instanceScalarOverrides[sp.Name] = sp.Value;
                instanceScalarEntries.Add(new { sp.Name, sp.Association, sp.Index, sp.Value });
            }
            foreach (var vp in directVectors)
            {
                var rgba = new[] { vp.Value.X, vp.Value.Y, vp.Value.Z, vp.Value.W };
                instanceVectorOverrides[vp.Name] = rgba;
                instanceVectorEntries.Add(new { vp.Name, vp.Association, vp.Index, Value = rgba });
            }
            foreach (var tp in directTextures)
            {
                if (tp.Texture is { } texObj)
                {
                    var texKey = RegisterTexture(texObj);
                    instanceTextureOverrides[tp.Name] = texKey;
                    instanceTextureEntries.Add(new
                    {
                        tp.Name,
                        tp.Association,
                        tp.Index,
                        TextureKey = texKey,
                        PackagePath = GetPakPackagePath(texObj)
                    });
                }
            }
        }

        // Post process / domain settings live on the root UMaterial
        var rootMat = matAsset.RootMaterial();
        string? blendableLocation = null;
        int blendablePriority = 0;
        bool isBlendable = true, blendableOutputAlpha = false;
        if (rootMat is not null)
        {
            try
            {
                var tag = rootMat.Properties.FirstOrDefault(pt => pt.Name.Text == "BlendableLocation")?.Tag;
                blendableLocation = tag?.GenericValue?.ToString();
            }
            catch { }
            try { blendablePriority = rootMat.GetOrDefault("BlendablePriority", 0); } catch { }
            try { isBlendable = rootMat.GetOrDefault("bIsBlendable", true); } catch { }
            try { blendableOutputAlpha = rootMat.GetOrDefault("BlendableOutputAlpha", false); } catch { }
        }

        var exportName = variantExportNameOverride ?? GetUniqueMaterialExportName(matAsset);
        // Extract CachedExpressionData.FunctionInfos (Engine MFs + Game MF_* assets) for 1:1 recognition & auto-export
        var functionInfos = MaterialFunctionMiner.ExtractFunctionInfos(matAsset.CookedMaterial ?? matAsset.RootMaterial());
        var referencedMaterialFunctions = new List<object>();
        if (matAsset.CookedMaterial?.Owner?.Provider is { } matProvider)
        {
            foreach (var fiPath in functionInfos)
            {
                if (fiPath.StartsWith("/Engine/", StringComparison.OrdinalIgnoreCase)) continue;
                var mfPak = MaterialFunctionMiner.ResolveUePathToPakPath(matProvider, fiPath);
                if (!string.IsNullOrEmpty(mfPak))
                {
                    referencedMaterialFunctions.Add(new
                    {
                        Name = Path.GetFileNameWithoutExtension(mfPak),
                        ObjectPath = fiPath,
                        PackagePath = mfPak
                    });
                }
            }
        }

        var engineVersion = matAsset.CookedMaterial?.Owner?.Provider?.Versions.Game.ToString() ?? "Unknown";
        var viewCbRemap = BuildViewCbRemap(matAsset.CookedMaterial?.Owner?.Provider);
        var effectivePackagePath = forceAsVariantRoot && !string.IsNullOrEmpty(effectivePermKey)
            ? GetPakPackagePath(rootAsset.CookedMaterial, rootAsset.Name)
            : GetPakPackagePath(matAsset.CookedMaterial, matAsset.Name);

        var payload = new
        {
            EngineVersion = engineVersion,
            ViewCbRemap = viewCbRemap,
            PsShaderType = psShaderType,
            PsLooseTextureRegs = psLooseTextureRegs,
            PsInputSignature = psInputSignature,
            PsOutputSignature = psOutputSignature,
            VsInputSignature = vsInputSignature,
            VsOutputSignature = vsOutputSignature,
            DistInputSignature = distInputSignature,
            DistOutputSignature = distOutputSignature,
            BlendableLocation = blendableLocation,
            BlendablePriority = blendablePriority,
            IsBlendable = isBlendable,
            BlendableOutputAlpha = blendableOutputAlpha,
            Name = exportName,
            OriginalName = forceAsVariantRoot ? exportName : matAsset.Name,
            AssetExportType = forceAsVariantRoot ? "Material" : (matAsset.CookedMaterial?.ExportType ?? "Material"),
            PackagePath = effectivePackagePath,
            FunctionInfos = functionInfos,
            ReferencedMaterialFunctions = referencedMaterialFunctions,
            IsMaterialInstance = !forceAsVariantRoot && isActualMi && parentMaterialJson is not null,
            IsMaterialInstanceDynamic = !forceAsVariantRoot && matAsset.CookedMaterial is UMaterialInstanceDynamic,
            ParentName = forceAsVariantRoot ? variantParentName : (variantParentName ?? matAsset.Parent?.Name),
            VariantParentName = variantParentName,
            UsesStaticVariantParent = !forceAsVariantRoot && useStaticVariantParent,
            StaticSwitchIndexJson = staticSwitchIndexJson,
            StaticPermutationKey = effectivePermKey,
            ParentPath = forceAsVariantRoot ? null : (matAsset.Parent?.CookedMaterial is not null ? GetPakPackagePath(matAsset.Parent.CookedMaterial) : null),
            ParentMaterialJson = forceAsVariantRoot ? null : parentMaterialJson,
            BasePropertyOverrides = forceAsVariantRoot ? null : matAsset.GetBasePropertyOverridesForExport(),
            InstanceScalarOverrides = instanceScalarOverrides,
            InstanceVectorOverrides = instanceVectorOverrides,
            InstanceTextureOverrides = instanceTextureOverrides,
            InstanceScalarEntries = instanceScalarEntries,
            InstanceVectorEntries = instanceVectorEntries,
            InstanceTextureEntries = instanceTextureEntries,
            StaticSwitchParameters = staticSwitchParameters,
            BlendMode = propsSource.BlendMode.ToString(),
            ShadingModel = propsSource.ShadingModel.ToString(),
            ShadingModels = propsSource.GetEffectiveShadingModels(),
            MaterialDomain = propsSource.MaterialDomain.ToString(),
            TwoSided = propsSource.TwoSided,
            OpacityMaskClipValue = propsSource.OpacityMaskClipValue,
            DitherOpacityMask = propsSource.DitherOpacityMask,
            TangentSpaceNormal = propsSource.TangentSpaceNormal,
            CastDynamicShadowAsMasked = propsSource.CastDynamicShadowAsMasked,
            TranslucencyLightingMode = propsSource.TranslucencyLightingMode.ToString(),
            AllowTranslucentCustomDepthWrites = propsSource.AllowTranslucentCustomDepthWrites,
            RefractionMethod = propsSource.RefractionMethod,
            T3dFile = t3dPath,
            PixelShaderAsm = pixelShaderAsm,
            VertexShaderAsm = vertexShaderAsm,
            DistortionShaderAsm = distortionShaderAsm,
            DistMaterialCbSlot = distMaterialCbSlot,
            DistViewCbSlot = distViewCbSlot,
            DistTextureSlots = distTextureSlots,
            DistTextureParamNames = distTextureParamNames,
            DistTextureSamplerSources = distTextureSamplerSources,
            ScalarParameters = scalarParams,
            VectorParameters = vectorParams,
            CbVectorCount = cbVectorCount,
            PsMaterialCbSlot = psMaterialCbSlot,
            PsViewCbSlot = psViewCbSlot,
            PsMpcCbSlot = psMpcCbSlot,
            PsMpcCbSlots = psMpcCbSlots,
            VsMaterialCbSlot = vsMaterialCbSlot,
            VsViewCbSlot = vsViewCbSlot,
            VsMpcCbSlot = vsMpcCbSlot,
            VsMpcCbSlots = vsMpcCbSlots,
            PsVertexFactory = psVertexFactory,
            PsTextureSlots = psTextureSlots,
            VsTextureSlots = vsTextureSlots,
            PsTextureParamNames = psTextureParamNames,
            VsTextureParamNames = vsTextureParamNames,
            PsTextureSamplerSources = psTextureSamplerSources,
            VsTextureSamplerSources = vsTextureSamplerSources,
            EvaluatedCbSlots = evaluatedCbSlots,
            CbSlotParamNames = cbSlotParamNames,
            PreshaderSlotAsts = preshaderSlotAsts,
            ParameterCollections = parameterCollections,
            OrderedScalarParams = orderedScalarParams,
            OrderedVectorParams = orderedVectorParams,
            Textures = exportedTextures,
            TexturePaths = exportedTexturePaths,
            TextureMetadata = exportedTextureMetadata,
            GraphNodes = graphNodes,
            GraphLinks = graphLinks,
            NodeCount = graph.Nodes.Count + 1,
            CommentGroups = graph.Comments.Select(c => c.Text).ToArray()
        };

        var jsonPath = Path.Combine(outDir, "material.json");
        File.WriteAllText(jsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        return (jsonPath, t3dPath);
    }

    private static void WriteLodToObj(MeshLodDto<MeshVertex> lod, string objPath)
    {
        var sb = new StringBuilder(lod.Vertices.Length * 48);
        sb.AppendLine("# Exported by UExplorer Unreal Bridge");
        foreach (var v in lod.Vertices)
        {
            // Negate Y to convert UE left-handed coordinates into right-handed OBJ space
            // so UE5's OBJ importer flips Y back without inverting face winding/normals.
            sb.AppendFormat(CultureInfo.InvariantCulture, "v {0:0.######} {1:0.######} {2:0.######}\n", v.Position.X, -v.Position.Y, v.Position.Z);
        }
        foreach (var v in lod.Vertices)
        {
            sb.AppendFormat(CultureInfo.InvariantCulture, "vt {0:0.######} {1:0.######}\n", v.Uv.U, 1f - v.Uv.V);
        }
        foreach (var v in lod.Vertices)
        {
            sb.AppendFormat(CultureInfo.InvariantCulture, "vn {0:0.######} {1:0.######} {2:0.######}\n", v.Normal.X, -v.Normal.Y, v.Normal.Z);
        }

        foreach (var sec in lod.Sections.OrderBy(s => s.MaterialIndex))
        {
            sb.AppendLine($"usemtl MaterialSlot_{sec.MaterialIndex}");
            var first = sec.FirstIndex;
            var count = sec.NumFaces * 3;
            for (var i = 0; i + 2 < count && first + i + 2 < lod.Indices.Length; i += 3)
            {
                var i0 = lod.Indices[first + i] + 1;
                var i1 = lod.Indices[first + i + 1] + 1;
                var i2 = lod.Indices[first + i + 2] + 1;
                sb.AppendLine($"f {i0}/{i0}/{i0} {i1}/{i1}/{i1} {i2}/{i2}/{i2}");
            }
        }
        File.WriteAllText(objPath, sb.ToString());
    }

    private static (IReadOnlyList<object> Inputs, IReadOnlyList<object> Outputs) ExtractDxbcSignatures(byte[]? code)
    {
        if (code is null || code.Length < 32 || !DxbcContainer.TryReadSignatures(code, out var inputs, out var outputs))
            return ([], []);

        static IReadOnlyList<object> Project(DxbcContainer.DxbcSignatureElement[] elems) =>
            elems.Select(e => (object) new
            {
                e.SemanticName,
                e.SemanticIndex,
                e.SystemValueType,
                e.ComponentType,
                e.Register,
                e.Mask,
                e.ReadWriteMask,
                e.Stream
            }).ToArray();

        return (Project(inputs), Project(outputs));
    }

    private static Dictionary<string, int>? BuildViewCbRemap(IFileProvider? provider)
    {
        if (provider is null) return null;
        var game = provider.Versions.Game;
        // Detect Fortnite release version from mounted archive path when available (needed to separate 14.x/15.x from 16.x inside GAME_UE4_26)
        int fnMajor = -1;
        if (provider is CUE4Parse.FileProvider.Vfs.IVfsFileProvider vfs)
        {
            var samplePath = vfs.MountedVfs.FirstOrDefault()?.Path;
            if (!string.IsNullOrEmpty(samplePath))
            {
                var m = Regex.Match(samplePath, @"Release-(\d{1,3})\.(\d{1,3})", RegexOptions.IgnoreCase);
                if (m.Success) int.TryParse(m.Groups[1].Value, out fnMajor);
            }
        }

        // Canonical View CB slot table in UExplorerShaderTranslator.cpp is UE 4.27 (Fortnite 16.50 / 17.50 / 18.40).
        if (fnMajor is 16 or 17 or 18) return null;
        if (fnMajor == 1 || (fnMajor < 0 && game <= CUE4Parse.UE4.Versions.EGame.GAME_UE4_18))
        {
            return new Dictionary<string, int>
            {
                ["40"] = 44, ["41"] = 45, ["42"] = 46, ["43"] = 47,
                ["60"] = 67, ["62"] = 70,
                ["121"] = 129, ["122"] = 130, ["123"] = 132,
                ["130"] = 141, ["131"] = 142, ["132"] = 143
            };
        }
        if (fnMajor is >= 2 and <= 4 || (fnMajor < 0 && game == CUE4Parse.UE4.Versions.EGame.GAME_UE4_19))
        {
            return new Dictionary<string, int>
            {
                ["40"] = 44, ["41"] = 45, ["42"] = 46, ["43"] = 47,
                ["60"] = 67, ["62"] = 70,
                ["121"] = 129, ["122"] = 130, ["123"] = 132,
                ["131"] = 141, ["132"] = 142, ["133"] = 143
            };
        }
        if (fnMajor is 5 or 6 or 7 || (fnMajor < 0 && game is CUE4Parse.UE4.Versions.EGame.GAME_UE4_20 or CUE4Parse.UE4.Versions.EGame.GAME_UE4_21))
        {
            return new Dictionary<string, int>
            {
                ["40"] = 44, ["41"] = 45, ["42"] = 46, ["43"] = 47,
                ["59"] = 67, ["60"] = 67, ["62"] = 70,
                ["121"] = 129, ["122"] = 130,
                ["126"] = 136, ["127"] = 137, ["128"] = 138, ["129"] = 139,
                ["130"] = 140, ["131"] = 141, ["132"] = 142, ["133"] = 143, ["134"] = 145
            };
        }
        if (fnMajor == 8)
        {
            return new Dictionary<string, int>
            {
                ["40"] = 44, ["41"] = 45, ["42"] = 46, ["43"] = 47,
                ["59"] = 67, ["60"] = 67, ["62"] = 70,
                ["121"] = 129, ["122"] = 130,
                ["126"] = 136, ["127"] = 137, ["128"] = 138,
                ["129"] = 139, ["130"] = 140, ["131"] = 141,
                ["132"] = 142, ["133"] = 143, ["134"] = 144, ["135"] = 145
            };
        }
        if (fnMajor is 9 or 10 || (fnMajor < 0 && game == CUE4Parse.UE4.Versions.EGame.GAME_UE4_23))
        {
            return new Dictionary<string, int>
            {
                ["63"] = 67, ["64"] = 67, ["66"] = 70,
                ["125"] = 129, ["126"] = 130,
                ["130"] = 136, ["131"] = 137, ["132"] = 138, ["133"] = 139,
                ["134"] = 140, ["135"] = 141, ["136"] = 142, ["137"] = 143,
                ["138"] = 144, ["139"] = 145
            };
        }
        if (fnMajor == 11)
        {
            return new Dictionary<string, int>
            {
                ["63"] = 67, ["64"] = 67, ["66"] = 70,
                ["125"] = 129, ["126"] = 130,
                ["131"] = 136, ["132"] = 137, ["133"] = 138, ["134"] = 139,
                ["135"] = 140, ["136"] = 141, ["137"] = 142, ["138"] = 143,
                ["139"] = 144, ["140"] = 145
            };
        }
        if (fnMajor is 12 or 13 || (fnMajor < 0 && game is CUE4Parse.UE4.Versions.EGame.GAME_UE4_24 or CUE4Parse.UE4.Versions.EGame.GAME_UE4_25))
        {
            return new Dictionary<string, int>
            {
                ["134"] = 135, ["135"] = 136, ["136"] = 137, ["137"] = 138,
                ["138"] = 139, ["139"] = 140, ["140"] = 141, ["141"] = 142, ["142"] = 143,
                ["144"] = 145, ["153"] = 154, ["160"] = 161, ["177"] = 183
            };
        }
        if (fnMajor is 14 or 15)
        {
            return new Dictionary<string, int>
            {
                ["134"] = 135, ["135"] = 136, ["136"] = 137, ["137"] = 138,
                ["138"] = 139, ["139"] = 140, ["140"] = 141, ["141"] = 142, ["142"] = 143,
                ["144"] = 145, ["153"] = 154, ["160"] = 161, ["182"] = 183
            };
        }
        if (fnMajor is 19 or 20 or 21 || (fnMajor < 0 && game == CUE4Parse.UE4.Versions.EGame.GAME_UE5_0))
        {
            return new Dictionary<string, int>
            {
                ["67"] = 65, ["68"] = 66, ["72"] = 70,
                ["121"] = 126, ["124"] = 129, ["125"] = 130, ["127"] = 132,
                ["130"] = 135, ["131"] = 136, ["132"] = 137, ["133"] = 138,
                ["134"] = 139, ["135"] = 140, ["137"] = 142, ["138"] = 143, ["140"] = 145,
                ["149"] = 154, ["151"] = 183, ["155"] = 161, ["177"] = 183
            };
        }
        if (fnMajor == 22 || (fnMajor < 0 && game == CUE4Parse.UE4.Versions.EGame.GAME_UE5_1))
        {
            return new Dictionary<string, int>
            {
                ["35"] = 31,
                ["48"] = 44, ["49"] = 45, ["50"] = 46, ["51"] = 47,
                ["71"] = 65, ["76"] = 70,
                ["125"] = 126, ["128"] = 129, ["129"] = 130,
                ["136"] = 135, ["137"] = 136, ["138"] = 137, ["139"] = 138,
                ["140"] = 139, ["141"] = 140, ["143"] = 142, ["144"] = 143, ["146"] = 145,
                ["183"] = 183, ["246"] = 183
            };
        }
        if (fnMajor is >= 40 and <= 41 || (fnMajor < 0 && game >= CUE4Parse.UE4.Versions.EGame.GAME_UE5_7))
        {
            return new Dictionary<string, int>
            {
                ["82"] = 65, ["89"] = 70, ["126"] = 67, ["128"] = 70,
                ["148"] = 126, ["152"] = 129, ["153"] = 130, ["156"] = 132, ["157"] = 133,
                ["160"] = 135, ["161"] = 136, ["162"] = 137, ["163"] = 138,
                ["164"] = 139, ["165"] = 140, ["167"] = 142, ["168"] = 143, ["169"] = 144, ["171"] = 145, ["178"] = 152, ["187"] = 161, ["209"] = 183
            };
        }
        return null;
    }

    private static string ShortHash6(string text)
    {
        var hash = System.Security.Cryptography.SHA256.HashData(System.Text.Encoding.UTF8.GetBytes(text ?? string.Empty));
        return Convert.ToHexString(hash.AsSpan(0, 3)).ToLowerInvariant();
    }

    private static object BuildTextureMetadataEntry(
        string key,
        UTexture texObj,
        string pkgPath,
        string pngPath,
        string? samplerSource,
        out string? outTexJsonPath,
        bool skipTypedWrite = false,
        string? cachedTexJsonPath = null)
    {
        var pxFmt = texObj.PlatformData?.PixelFormat;
        if (string.IsNullOrWhiteSpace(pxFmt))
            pxFmt = texObj.Format.ToString();

        var isVt = false;
        try
        {
            isVt = texObj.GetOrDefault("VirtualTextureStreaming", false) || texObj.PlatformData?.VTData is not null;
        }
        catch { }

        var isCube = texObj is UTextureCube || texObj.ExportType.Equals("TextureCube", StringComparison.OrdinalIgnoreCase);
        var isVolume = texObj is UVolumeTexture || texObj.ExportType.Equals("VolumeTexture", StringComparison.OrdinalIgnoreCase);
        var isCurveAtlas = texObj is UCurveLinearColorAtlas || texObj.ExportType.Equals("CurveLinearColorAtlas", StringComparison.OrdinalIgnoreCase);
        var isRenderTarget = IsRenderTargetObject(texObj);
        string? texJsonPath = cachedTexJsonPath;
        if (!skipTypedWrite && isRenderTarget)
        {
            try
            {
                var typedDir = Path.Combine(Path.GetDirectoryName(pngPath) ?? "", $"{SanitizeName(key)}_rt");
                texJsonPath = WriteRenderTargetFiles(texObj, typedDir, key);
            }
            catch { }
        }
        else if (!skipTypedWrite && (isCube || isVolume))
        {
            try
            {
                var typedDir = Path.Combine(Path.GetDirectoryName(pngPath) ?? "", $"{SanitizeName(key)}_meta");
                texJsonPath = WriteTextureFiles(texObj, typedDir, key)?.TextureJsonPath;
            }
            catch { }
        }
        else if (!skipTypedWrite && isCurveAtlas)
        {
            try
            {
                var typedDir = Path.Combine(Path.GetDirectoryName(pngPath) ?? "", $"{SanitizeName(key)}_atlas");
                texJsonPath = WriteCurveAtlasFiles(texObj, typedDir);
            }
            catch { }
        }
        outTexJsonPath = texJsonPath;

        return new
        {
            Key = key,
            Name = texObj.Name,
            ExportType = texObj.ExportType,
            PackagePath = pkgPath,
            ObjectPath = texObj.GetPathName(),
            PngPath = pngPath,
            TextureJsonPath = texJsonPath ?? "",
            SRGB = texObj.SRGB,
            CompressionSettings = texObj.CompressionSettings.ToString(),
            LODGroup = texObj.LODGroup.ToString(),
            Filter = texObj.Filter.ToString(),
            AddressX = texObj.GetTextureAddressX().ToString(),
            AddressY = texObj.GetTextureAddressY().ToString(),
            PixelFormat = pxFmt,
            IsNormalMap = texObj.IsNormalMap,
            IsHDR = texObj.IsHDR,
            IsVirtualTexture = isVt,
            IsCube = isCube,
            IsVolume = isVolume,
            IsCurveAtlas = isCurveAtlas,
            IsRenderTarget = isRenderTarget,
            SizeX = texObj.PlatformData?.SizeX ?? (isRenderTarget ? texObj.GetOrDefault("SizeX", 256) : 0),
            SizeY = texObj.PlatformData?.SizeY ?? (isRenderTarget ? texObj.GetOrDefault("SizeY", 256) : 0),
            SamplerSource = samplerSource ?? "SSM_FromTextureAsset"
        };
    }

    private static string? TrySaveTexturePng(UTexture tex, string texDir, string? fileNameOverride = null)
    {
        try
        {
            var safe = SanitizeName(string.IsNullOrWhiteSpace(fileNameOverride) ? tex.Name : fileNameOverride);
            var outPath = Path.Combine(texDir, $"{safe}.png");
            if (File.Exists(outPath))
                return outPath;
            var decoded = tex.Decode(2048, ExplorerBridge.ToExportOptions());
            if (decoded is null)
                return null;
            using var img = decoded.ToImage();
            img.SaveAsPng(outPath);
            return outPath;
        }
        catch
        {
            return null;
        }
    }

    private static string PrepareExportDir(string kind, string safeName)
    {
        Directory.CreateDirectory(ExportsDir);
        Directory.CreateDirectory(QueueDir);
        var dir = Path.Combine(ExportsDir, $"{kind}_{safeName}");
        Directory.CreateDirectory(dir);
        return dir;
    }

    private static string WriteManifestAndQueue(string kind, string assetName, string packagePath, string outDir, Dictionary<string, string> files)
    {
        var manifestPath = Path.Combine(outDir, "manifest.json");
        var manifest = new
        {
            SchemaVersion = 1,
            TimestampUtc = DateTime.UtcNow.ToString("O"),
            AssetKind = kind,
            AssetName = assetName,
            PackagePath = packagePath,
            OutputDirectory = outDir,
            Files = files
        };
        var json = JsonSerializer.Serialize(manifest, _jsonOpts);
        File.WriteAllText(manifestPath, json);

        if (!QueueForBridge)
            return manifestPath;

        var queueFile = Path.Combine(QueueDir, $"{DateTime.UtcNow:yyyyMMdd_HHmmss_fff}_{kind}_{SanitizeName(assetName)}.json");
        File.WriteAllText(queueFile, json);

        // Non-blocking ping to the UE5 UExplorerBridge plugin if it is running
        _ = Task.Run(async () =>
        {
            try
            {
                using var content = new StringContent(json, Encoding.UTF8, "application/json");
                await _http.PostAsync($"http://127.0.0.1:{BridgePort}/import", content);
            }
            catch
            {
                // UE5 plugin not running yet; manifest remains queued in QueueDir
            }
        });

        return manifestPath;
    }

    private static readonly System.Runtime.CompilerServices.ConditionalWeakTable<IFileProvider, Dictionary<string, string>> _pluginContentPrefixes = new();

    public static Dictionary<string, string> GetPluginContentPrefixes(IFileProvider prov)
    {
        return _pluginContentPrefixes.GetValue(prov, static p =>
        {
            var map = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
            foreach (var filePath in p.Files.Keys)
            {
                var contentIdx = filePath.IndexOf("/Content/", StringComparison.OrdinalIgnoreCase);
                if (contentIdx <= 0) continue;
                var pluginsIdx = filePath.IndexOf("/Plugins/", StringComparison.OrdinalIgnoreCase);
                if (pluginsIdx < 0 || pluginsIdx >= contentIdx) continue;
                var lastSlash = filePath.LastIndexOf('/', contentIdx - 1);
                if (lastSlash < 0 || lastSlash + 1 >= contentIdx) continue;
                var pluginName = filePath.Substring(lastSlash + 1, contentIdx - lastSlash - 1);
                if (!map.ContainsKey(pluginName))
                    map[pluginName] = filePath.Substring(0, contentIdx + 9); // includes "/Content/"
            }
            return map;
        });
    }

    private static string ResolvePakPackagePath(IFileProvider? prov, string? pkgName, string fallback = "")
    {
        if (string.IsNullOrWhiteSpace(pkgName))
            return fallback;

        var clean = pkgName.Replace('\\', '/');
        var dotIdx = clean.LastIndexOf('.');
        var slashIdx = clean.LastIndexOf('/');
        if (dotIdx > slashIdx)
            clean = clean[..dotIdx];

        if (prov is not null)
        {
            if (clean.StartsWith('/') && clean.Length > 1)
            {
                var secondSlash = clean.IndexOf('/', 1);
                if (secondSlash > 1)
                {
                    var rootSeg = clean[1..secondSlash];
                    var subPath = clean[(secondSlash + 1)..];
                    var prefixes = GetPluginContentPrefixes(prov);
                    if (prefixes.TryGetValue(rootSeg, out var contentPrefix))
                        return contentPrefix + subPath;
                }
            }

            if (prov.TryGetGameFile(clean, out var gf) ||
                prov.TryGetGameFile(clean + ".uasset", out gf) ||
                prov.TryGetGameFile(clean + ".umap", out gf))
            {
                return gf.Path;
            }
            var fixedPath = prov.FixPath(clean);
            if (!string.IsNullOrWhiteSpace(fixedPath))
                return fixedPath;
        }
        return pkgName;
    }

    private static string GetPakPackagePath(UObject? obj, string fallback = "")
    {
        if (obj is null) return fallback;
        var pkgName = obj.Owner?.Name;
        var prov = obj.Owner?.Provider;
        if (!string.IsNullOrWhiteSpace(pkgName) && prov is not null)
            return ResolvePakPackagePath(prov, pkgName, obj.GetPathName());
        return obj.GetPathName();
    }

    private static readonly object GlobalMatCacheLock = new();

    private sealed class StaticSwitchVariantEntry
    {
        public string PermKey { get; set; } = "";
        public string Name { get; set; } = "";
        public string MaterialJsonPath { get; set; } = "";
        public Dictionary<string, bool> StaticSwitchParameters { get; set; } = new(StringComparer.OrdinalIgnoreCase);
    }

    private sealed class StaticSwitchIndexFile
    {
        public string RootName { get; set; } = "";
        public string VersionTag { get; set; } = "";
        public string RootPackagePath { get; set; } = "";
        public List<StaticSwitchVariantEntry> Variants { get; set; } = [];
    }

    private static (string IndexPath, int Count) RegisterStaticSwitchIndex(
        string sanRootName,
        string verTag,
        string rootPkg,
        string? rootJsonPath,
        Dictionary<string, bool> rootSwitches,
        string varName,
        string varPermKey,
        string varJsonPath,
        Dictionary<string, bool> varSwitches)
    {
        var idxKey = $"{verTag}|{rootPkg}|{sanRootName}";
        var idxDir = Path.Combine(ExportsDir, "_SharedMaterials");
        Directory.CreateDirectory(idxDir);
        var idxPath = Path.Combine(idxDir, $"{sanRootName}__{ShortHash6(idxKey)}__sw_index.json");

        lock (GlobalMatCacheLock)
        {
            StaticSwitchIndexFile index;
            if (File.Exists(idxPath))
            {
                try
                {
                    index = JsonSerializer.Deserialize<StaticSwitchIndexFile>(File.ReadAllText(idxPath)) ?? new StaticSwitchIndexFile();
                }
                catch
                {
                    index = new StaticSwitchIndexFile();
                }
            }
            else
            {
                index = new StaticSwitchIndexFile();
            }

            index.RootName = sanRootName;
            index.VersionTag = verTag;
            index.RootPackagePath = rootPkg;

            void Upsert(string permKey, string name, string jsonPath, Dictionary<string, bool> switches)
            {
                if (string.IsNullOrEmpty(jsonPath) || !File.Exists(jsonPath)) return;
                var existing = index.Variants.FirstOrDefault(v => string.Equals(v.PermKey, permKey, StringComparison.OrdinalIgnoreCase));
                if (existing is null)
                {
                    index.Variants.Add(new StaticSwitchVariantEntry
                    {
                        PermKey = permKey,
                        Name = name,
                        MaterialJsonPath = jsonPath,
                        StaticSwitchParameters = new Dictionary<string, bool>(switches, StringComparer.OrdinalIgnoreCase)
                    });
                }
                else
                {
                    existing.MaterialJsonPath = jsonPath;
                    existing.Name = name;
                    if (switches.Count > 0)
                        existing.StaticSwitchParameters = new Dictionary<string, bool>(switches, StringComparer.OrdinalIgnoreCase);
                }
            }

            if (!string.IsNullOrEmpty(rootJsonPath))
                Upsert("", sanRootName, rootJsonPath, rootSwitches);
            Upsert(varPermKey, varName, varJsonPath, varSwitches);

            // Keep root variant first so DefaultValue matches the root cooked shader.
            index.Variants = index.Variants
                .OrderBy(v => string.IsNullOrEmpty(v.PermKey) ? 0 : 1)
                .ThenBy(v => v.PermKey, StringComparer.OrdinalIgnoreCase)
                .ToList();

            File.WriteAllText(idxPath, JsonSerializer.Serialize(index, _jsonOpts));
            return (idxPath, index.Variants.Count);
        }
    }
    private static readonly Dictionary<string, (string JsonPath, string T3dPath)> _globalExportedMaterialCache = new(StringComparer.OrdinalIgnoreCase);

    private static string GetGlobalMaterialVersionTag(MaterialAsset matAsset)
    {
        var verTag = "default";
        var prov = matAsset.CookedMaterial?.Owner?.Provider;
        if (prov is not null)
        {
            verTag = prov.Versions.Game.ToString();
            if (prov is CUE4Parse.FileProvider.Vfs.IVfsFileProvider vfs)
            {
                var samplePath = vfs.MountedVfs.FirstOrDefault()?.Path;
                if (!string.IsNullOrEmpty(samplePath))
                {
                    var m = Regex.Match(samplePath, @"Release-(\d{1,3})\.(\d{1,3})", RegexOptions.IgnoreCase);
                    if (m.Success) verTag += $"_{m.Groups[1].Value}.{m.Groups[2].Value}";
                }
            }
        }
        return verTag;
    }

    private static string BuildGlobalMaterialCacheKey(MaterialAsset matAsset, out string cleanName)
    {
        cleanName = GetUniqueMaterialExportName(matAsset);
        var pkgPath = GetPakPackagePath(matAsset.CookedMaterial, matAsset.Name);
        var verTag = GetGlobalMaterialVersionTag(matAsset);
        return $"{verTag}|{pkgPath}|{cleanName}";
    }

    private static bool TryGetSharedMaterialJson(MaterialAsset matAsset, out string jsonPath, out string t3dPath)
    {
        jsonPath = "";
        t3dPath = "";
        var key = BuildGlobalMaterialCacheKey(matAsset, out _);
        lock (GlobalMatCacheLock)
        {
            if (_globalExportedMaterialCache.TryGetValue(key, out var cached) && File.Exists(cached.JsonPath))
            {
                jsonPath = cached.JsonPath;
                t3dPath = cached.T3dPath;
                return true;
            }
        }
        return false;
    }

    private static (string JsonPath, string T3dPath) GetOrExportMaterialFiles(
        MaterialAsset matAsset,
        string fallbackParentDir,
        HashSet<string>? visitedMaterials = null)
    {
        var key = BuildGlobalMaterialCacheKey(matAsset, out var cleanName);
        lock (GlobalMatCacheLock)
        {
            if (_globalExportedMaterialCache.TryGetValue(key, out var cached) && File.Exists(cached.JsonPath))
                return cached;
        }

        // Write shared materials once under Exports\_SharedMaterials so meshes, MIs, Niagaras, blueprints, and levels reuse them.
        var sharedRoot = Path.Combine(ExportsDir, "_SharedMaterials");
        var outDir = Path.Combine(sharedRoot, $"{cleanName}__{ShortHash6(key)}");
        Directory.CreateDirectory(outDir);
        var result = WriteMaterialFiles(matAsset, outDir, visitedMaterials);
        lock (GlobalMatCacheLock)
        {
            _globalExportedMaterialCache[key] = result;
        }
        return result;
    }

    private static string GetCleanStaticVariantName(MaterialAsset rootAsset, string permKey)
    {
        return SanitizeName(rootAsset.Name);
    }

    private static string GetUniqueMaterialExportName(MaterialAsset matAsset)
    {
        var baseName = SanitizeName(matAsset.Name);
        if (matAsset.CookedMaterial is UMaterialInstanceDynamic ||
            matAsset.Name.StartsWith("MaterialInstanceDynamic", StringComparison.OrdinalIgnoreCase))
        {
            var parentBase = matAsset.Parent is not null ? SanitizeName(matAsset.Parent.Name) : baseName;
            return $"{parentBase}_Dyn";
        }
        return baseName;
    }

    private static ExportOutcome ExportBuildingTextureData(UObject tdObj, Action<string>? log)
    {
        var safeName = SanitizeName(tdObj.Name);
        var outDir = PrepareExportDir("TextureData", safeName);
        var texDir = Path.Combine(outDir, "Textures");
        var matsDir = Path.Combine(outDir, "Materials");
        Directory.CreateDirectory(texDir);
        Directory.CreateDirectory(matsDir);

        var btd = tdObj as CUE4Parse.GameTypes.FN.Assets.Exports.DataAssets.UBuildingTextureData;
        var diffIdx = btd?.Diffuse ?? tdObj.GetOrDefault("Diffuse", new FPackageIndex());
        var normIdx = btd?.Normal ?? tdObj.GetOrDefault("Normal", new FPackageIndex());
        var specIdx = btd?.Specular ?? tdObj.GetOrDefault("Specular", new FPackageIndex());
        var overIdx = btd?.OverrideMaterial ?? tdObj.GetOrDefault("OverrideMaterial", new FPackageIndex());
        var tint = btd?.TintColor ?? tdObj.GetOrDefault<CUE4Parse.UE4.Objects.Core.Math.FColor?>("TintColor");

        string? ExportSlotTex(FPackageIndex idx)
        {
            if (idx is not { IsNull: false } || !idx.TryLoad<UTexture>(out var tex) || tex is null)
                return null;
            var metaDir = Path.Combine(texDir, SanitizeName(tex.Name) + "_meta");
            Directory.CreateDirectory(metaDir);
            if (IsRenderTargetObject(tex)) return WriteRenderTargetFiles(tex, metaDir);
            return WriteTextureFiles(tex, metaDir)?.TextureJsonPath;
        }

        var diffJson = ExportSlotTex(diffIdx);
        var normJson = ExportSlotTex(normIdx);
        var specJson = ExportSlotTex(specIdx);
        string? overMatJson = null;
        if (overIdx is { IsNull: false } && overIdx.TryLoad<UUnrealMaterial>(out var overMat) && overMat is not null)
        {
            (overMatJson, _) = GetOrExportMaterialFiles(new MaterialAsset(overMat), matsDir);
        }

        var tdJsonPath = Path.Combine(outDir, "texturedata.json");
        var payload = new
        {
            Name = tdObj.Name,
            ExportType = tdObj.ExportType,
            PackagePath = GetPakPackagePath(tdObj),
            DiffuseJson = diffJson,
            NormalJson = normJson,
            SpecularJson = specJson,
            OverrideMaterialJson = overMatJson,
            TintColor = tint is { } c ? new[] { c.R / 255f, c.G / 255f, c.B / 255f, c.A / 255f } : null,
            Type = tdObj.Properties.FirstOrDefault(p => p.Name.Text == "Type")?.Tag?.GenericValue?.ToString(),
            ResourceType = tdObj.Properties.FirstOrDefault(p => p.Name.Text == "ResourceType")?.Tag?.GenericValue?.ToString(),
            ResourceCost = tdObj.GetOrDefault("ResourceCost", 0)
        };
        File.WriteAllText(tdJsonPath, JsonSerializer.Serialize(payload, _jsonOpts));

        var manifestPath = WriteManifestAndQueue("TextureData", tdObj.Name, GetPakPackagePath(tdObj), outDir,
            new Dictionary<string, string> { ["TextureDataJson"] = tdJsonPath });
        log?.Invoke($"[Export to Unreal] Exported BuildingTextureData '{tdObj.Name}' -> {outDir}");
        return new ExportOutcome(true, "TextureData", tdObj.Name, outDir, manifestPath, $"Exported BuildingTextureData '{tdObj.Name}'");
    }

    private static string SanitizeName(string name)
    {
        if (string.IsNullOrWhiteSpace(name)) return "Asset";
        var invalid = Path.GetInvalidFileNameChars();
        return string.Concat(name.Select(c => invalid.Contains(c) ? '_' : c));
    }
}
