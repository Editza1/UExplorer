using System.Numerics;
using System.Text.Json;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Material;
using CUE4Parse.UE4.Assets.Exports.StaticMesh;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.UObject;
using UExplorer.Scene;

namespace UExplorer.Export;

public static partial class UnrealBridgeExporter
{
    /// <summary>
    /// Exports a cooked UE4/UE5 Cascade <c>UParticleSystem</c> asset into the standard <c>niagara.json</c>
    /// bridge package so UE 5.6–5.9 imports it cleanly as a native <c>UNiagaraSystem</c>.
    /// </summary>
    private static ExportOutcome ExportCascade(UObject psObj, Action<string>? log)
    {
        var safeName = SanitizeName(psObj.Name);
        var outDir = PrepareExportDir("Niagara", safeName);
        var meshesDir = Path.Combine(outDir, "Meshes");
        var matsDir = Path.Combine(outDir, "Materials");
        Directory.CreateDirectory(meshesDir);
        Directory.CreateDirectory(matsDir);

        var exportedMeshes = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var exportedMats = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var niagaraJsonPath = WriteCascadeFiles(psObj, outDir, meshesDir, matsDir, exportedMeshes, exportedMats);

        var manifestPath = WriteManifestAndQueue("Niagara", psObj.Name, GetPakPackagePath(psObj), outDir, new Dictionary<string, string>
        {
            ["NiagaraJson"] = niagaraJsonPath
        });
        log?.Invoke($"[Export to Unreal] Exported Cascade ParticleSystem '{psObj.Name}' -> {outDir} ({exportedMeshes.Count} meshes, {exportedMats.Count} materials)");
        return new ExportOutcome(true, "ParticleSystem", psObj.Name, outDir, manifestPath, $"Exported Cascade '{psObj.Name}' as Niagara");
    }

    private static string WriteCascadeFiles(
        UObject psObj,
        string outDir,
        string meshesDir,
        string matsDir,
        Dictionary<string, string> exportedMeshes,
        Dictionary<string, string> exportedMats)
    {
        var niagaraJsonPath = Path.Combine(outDir, "niagara.json");

        string? EnsureMat(UUnrealMaterial? uMat)
        {
            if (uMat is null) return null;
            var mat = new MaterialAsset(uMat);
            var key = mat.CookedMaterial?.GetPathName() ?? mat.Name;
            if (exportedMats.TryGetValue(key, out var existing))
                return existing;
            var mDir = Path.Combine(matsDir, GetUniqueMaterialExportName(mat));
            Directory.CreateDirectory(mDir);
            var (mJson, _) = WriteMaterialFiles(mat, mDir);
            exportedMats[key] = mJson;
            return mJson;
        }

        var spriteList = new List<object>();
        var meshList = new List<object>();
        var lightList = new List<object>();

        if (!psObj.TryGetValue(out FPackageIndex[] emitters, "Emitters") || emitters is null)
            emitters = [];

        foreach (var emIdx in emitters)
        {
            if (emIdx is null || emIdx.IsNull) continue;
            if (!TryLoadCascadeObj(emIdx, out var emObj) || emObj is null) continue;

            var emitterName = emObj.GetOrDefault<FName>("EmitterName").Text;
            if (string.IsNullOrWhiteSpace(emitterName) || emitterName == "None")
                emitterName = emObj.Name;

            if (!emObj.TryGetValue(out FPackageIndex[] lodIndices, "LODLevels") || lodIndices is null || lodIndices.Length == 0)
                continue;

            // Pick highest-detail enabled LODLevel
            UObject? lodObj = null;
            foreach (var li in lodIndices)
            {
                if (li is null || li.IsNull || !TryLoadCascadeObj(li, out var cand) || cand is null) continue;
                var bEnabled = cand.GetOrDefault("bEnabled", true);
                if (bEnabled) { lodObj = cand; break; }
            }
            if (lodObj is null) continue;

            var reqMod = LoadCascadePropObj(lodObj, "RequiredModule");
            var spawnMod = LoadCascadePropObj(lodObj, "SpawnModule");
            var typeDataMod = LoadCascadePropObj(lodObj, "TypeDataModule");
            var modules = new List<UObject>();
            if (lodObj.TryGetValue(out FPackageIndex[] modIdxs, "Modules") && modIdxs is not null)
            {
                foreach (var mi in modIdxs)
                {
                    if (mi is not null && !mi.IsNull && TryLoadCascadeObj(mi, out var mo) && mo is not null && mo.GetOrDefault("bEnabled", true))
                        modules.Add(mo);
                }
            }

            // RequiredModule
            UUnrealMaterial? uMat = null;
            if (reqMod is not null && reqMod.TryGetValue(out FPackageIndex matIdx, "Material") && matIdx is { IsNull: false })
            {
                if (TryLoadCascadeObj(matIdx, out var matObj)) uMat = matObj as UUnrealMaterial;
            }
            var duration = reqMod?.GetOrDefault("EmitterDuration", 1.0f) ?? 1.0f;
            if (!float.IsFinite(duration) || duration <= 0.05f) duration = 1.0f;
            var loops = reqMod?.GetOrDefault("EmitterLoops", 0) ?? 0;
            var localSpace = reqMod?.GetOrDefault("bUseLocalSpace", false) ?? false;
            var subH = Math.Max(1, reqMod?.GetOrDefault("SubImages_Horizontal", 1) ?? 1);
            var subV = Math.Max(1, reqMod?.GetOrDefault("SubImages_Vertical", 1) ?? 1);

            // SpawnModule
            var spawnRate = 10.0f;
            var burstCount = 0;
            var isBurst = false;
            if (spawnMod is not null)
            {
                var rateDist = ReadRawDistFloat(spawnMod, "Rate", 10.0f);
                var rateScaleDist = ReadRawDistFloat(spawnMod, "RateScale", 1.0f);
                spawnRate = Math.Max(0f, rateDist.Mean * rateScaleDist.Mean);
                if (spawnMod.TryGetValue(out FStructFallback[] bursts, "BurstList") && bursts is { Length: > 0 })
                {
                    foreach (var b in bursts)
                    {
                        if (b is null) continue;
                        var cnt = b.GetOrDefault("Count", 0);
                        if (cnt > 0) burstCount += cnt;
                    }
                    if (burstCount > 0 && spawnRate < 0.1f) isBurst = true;
                }
            }
            var peakActive = Math.Max(1, lodObj.GetOrDefault("PeakActiveParticles", 0));

            // TypeDataModule
            var isMesh = typeDataMod is not null && typeDataMod.ExportType.Contains("TypeDataMesh", StringComparison.OrdinalIgnoreCase);
            var isGpu = typeDataMod is not null && typeDataMod.ExportType.Contains("TypeDataGpu", StringComparison.OrdinalIgnoreCase);
            var isRibbon = typeDataMod is not null &&
                           (typeDataMod.ExportType.Contains("TypeDataRibbon", StringComparison.OrdinalIgnoreCase) ||
                            typeDataMod.ExportType.Contains("TypeDataTrail", StringComparison.OrdinalIgnoreCase));
            UStaticMesh? meshAsset = null;
            if (isMesh && typeDataMod is not null &&
                typeDataMod.TryGetValue(out FPackageIndex mIdx, "Mesh") && mIdx is { IsNull: false } &&
                TryLoadCascadeObj(mIdx, out var mObj) && mObj is UStaticMesh sm)
            {
                meshAsset = sm;
                var overrideMat = typeDataMod.GetOrDefault("bOverrideMaterial", false);
                if (!overrideMat && uMat is null && sm.Materials is { Length: > 0 } && sm.Materials[0] is { IsNull: false })
                {
                    if (TryLoadCascadeObj(sm.Materials[0], out var smMat))
                        uMat = smMat as UUnrealMaterial;
                }
            }
            if (isMesh && meshAsset is null) isMesh = false;

            // Aggregate standard Cascade modules
            var lifetime = 1.0f;
            var startSize = new Vector3(isMesh ? 1f : 25f, isMesh ? 1f : 25f, isMesh ? 1f : 1f);
            var startColor = new Vector4(1f, 1f, 1f, 1f);
            var initVelMean = Vector3.Zero;
            var initVelSpread = Vector3.Zero;
            var radialSpeed = 0f;
            var gravityZ = 0f;
            var drag = 0f;
            var spawnShape = "Box";
            var spawnCenter = Vector3.Zero;
            var spawnSize = Vector3.Zero;
            var spawnRadius = 0f;
            var spawnHeight = 0f;
            var initRotEuler = Vector3.Zero;
            var angVelDeg = Vector3.Zero;
            var sprRotRateDeg = 0f;
            var orbitRadPerSec = 0f;
            var hasLight = false;
            var lightColor = new Vector3(1f, 1f, 1f);
            var lightBrightness = 1.0f;
            var lightRadius = 200.0f;

            var colorCurveKeys = new List<(float Time, Vector4 Color)>();
            var scaleRgbKeys = new List<(float Time, Vector3 Scale)>();
            var alphaKeys = new List<(float Time, float Value)>();
            var sizeMulKeys = new List<(float Time, Vector3 Scale)>();
            var velOverLifeKeys = new List<(float Time, Vector3 Vel)>();
            var dynParam1Keys = new List<(float Time, float Value)>();
            var dynParam2Keys = new List<(float Time, float Value)>();

            foreach (var mod in modules)
            {
                var t = mod.ExportType;
                if (t.Contains("ParticleModuleLifetime", StringComparison.OrdinalIgnoreCase))
                {
                    var d = ReadRawDistFloat(mod, "Lifetime", 1.0f);
                    if (d.Mean > 0.02f) lifetime = Math.Clamp(d.Mean, 0.05f, 120f);
                }
                else if (t.Contains("ParticleModuleSizeMultiplyLife", StringComparison.OrdinalIgnoreCase))
                {
                    var d = ReadRawDistVector(mod, "LifeMultiplier", Vector3.One);
                    if (d.Samples.Count > 0) sizeMulKeys = d.Samples;
                }
                else if (t.EndsWith("ParticleModuleSize", StringComparison.OrdinalIgnoreCase))
                {
                    var d = ReadRawDistVector(mod, "StartSize", startSize);
                    startSize = d.Mean;
                    if (startSize.LengthSquared() < 1e-6f) startSize = Vector3.One;
                }
                else if (t.EndsWith("ParticleModuleColor", StringComparison.OrdinalIgnoreCase))
                {
                    var c = ReadRawDistVector(mod, "StartColor", Vector3.One);
                    var a = ReadRawDistFloat(mod, "StartAlpha", 1.0f);
                    startColor = new Vector4(c.Mean.X, c.Mean.Y, c.Mean.Z, a.Mean);
                }
                else if (t.Contains("ParticleModuleColorOverLife", StringComparison.OrdinalIgnoreCase))
                {
                    var c = ReadRawDistVector(mod, "ColorOverLife", Vector3.One);
                    var a = ReadRawDistFloat(mod, "AlphaOverLife", 1.0f);
                    var count = Math.Max(c.Samples.Count, a.Samples.Count);
                    if (count > 0)
                    {
                        colorCurveKeys.Clear();
                        for (var k = 0; k < count; k++)
                        {
                            var tm = count > 1 ? (float)k / (count - 1) : 0f;
                            var cv = EvalVecSamples(c.Samples, tm, c.Mean);
                            var av = EvalFloatSamples(a.Samples, tm, a.Mean);
                            colorCurveKeys.Add((tm, new Vector4(cv.X, cv.Y, cv.Z, av)));
                        }
                    }
                    else
                    {
                        startColor = new Vector4(c.Mean.X, c.Mean.Y, c.Mean.Z, a.Mean);
                    }
                }
                else if (t.Contains("ParticleModuleColorScaleOverLife", StringComparison.OrdinalIgnoreCase))
                {
                    var c = ReadRawDistVector(mod, "ColorScaleOverLife", Vector3.One);
                    var a = ReadRawDistFloat(mod, "AlphaScaleOverLife", 1.0f);
                    if (c.Samples.Count > 0) scaleRgbKeys = c.Samples;
                    if (a.Samples.Count > 0) alphaKeys = a.Samples;
                }
                else if (t.EndsWith("ParticleModuleVelocityOverLifetime", StringComparison.OrdinalIgnoreCase))
                {
                    var v = ReadRawDistVector(mod, "VelOverLife", Vector3.Zero);
                    if (v.Samples.Count > 0) velOverLifeKeys = v.Samples;
                }
                else if (t.EndsWith("ParticleModuleVelocity", StringComparison.OrdinalIgnoreCase))
                {
                    var v = ReadRawDistVector(mod, "StartVelocity", Vector3.Zero);
                    var r = ReadRawDistFloat(mod, "StartVelocityRadial", 0f);
                    initVelMean += v.Mean;
                    initVelSpread = Vector3.Max(initVelSpread, v.Spread);
                    radialSpeed += r.Mean;
                }
                else if (t.Contains("ParticleModuleAccelerationConstant", StringComparison.OrdinalIgnoreCase))
                {
                    if (mod.TryGetValue(out FVector acc, "Acceleration"))
                        gravityZ += acc.Z;
                }
                else if (t.EndsWith("ParticleModuleAcceleration", StringComparison.OrdinalIgnoreCase))
                {
                    var a = ReadRawDistVector(mod, "Acceleration", Vector3.Zero);
                    gravityZ += a.Mean.Z;
                }
                else if (t.Contains("ParticleModuleAccelerationDrag", StringComparison.OrdinalIgnoreCase))
                {
                    var d = ReadRawDistFloat(mod, "DragCoefficient", 0f);
                    if (d.Mean > 0f) drag = Math.Max(drag, d.Mean);
                }
                else if (t.Contains("ParticleModuleLocationPrimitiveSphere", StringComparison.OrdinalIgnoreCase))
                {
                    var r = ReadRawDistFloat(mod, "StartRadius", 0f);
                    var loc = ReadRawDistVector(mod, "StartLocation", Vector3.Zero);
                    spawnShape = "Cylinder";
                    spawnRadius = Math.Max(spawnRadius, r.Mean);
                    spawnHeight = Math.Max(spawnHeight, r.Mean * 2f);
                    spawnCenter = loc.Mean;
                }
                else if (t.Contains("ParticleModuleLocationPrimitiveCylinder", StringComparison.OrdinalIgnoreCase))
                {
                    var r = ReadRawDistFloat(mod, "StartRadius", 0f);
                    var h = ReadRawDistFloat(mod, "StartHeight", 0f);
                    var loc = ReadRawDistVector(mod, "StartLocation", Vector3.Zero);
                    spawnShape = "Cylinder";
                    spawnRadius = Math.Max(spawnRadius, r.Mean);
                    spawnHeight = Math.Max(spawnHeight, h.Mean);
                    spawnCenter = loc.Mean;
                }
                else if (t.EndsWith("ParticleModuleLocation", StringComparison.OrdinalIgnoreCase))
                {
                    var loc = ReadRawDistVector(mod, "StartLocation", Vector3.Zero);
                    spawnCenter = loc.Mean;
                    spawnSize = Vector3.Max(spawnSize, loc.Spread * 2f);
                }
                else if (t.EndsWith("ParticleModuleMeshRotation", StringComparison.OrdinalIgnoreCase))
                {
                    var rot = ReadRawDistVector(mod, "StartRotation", Vector3.Zero);
                    initRotEuler = rot.Mean * 360f;
                }
                else if (t.Contains("ParticleModuleMeshRotationRate", StringComparison.OrdinalIgnoreCase))
                {
                    var rr = ReadRawDistVector(mod, "StartRotationRate", Vector3.Zero);
                    angVelDeg += rr.Mean * 360f;
                }
                else if (t.EndsWith("ParticleModuleRotationRate", StringComparison.OrdinalIgnoreCase))
                {
                    var rr = ReadRawDistFloat(mod, "StartRotationRate", 0f);
                    sprRotRateDeg += rr.Mean * 360f;
                }
                else if (t.Contains("ParticleModuleOrbit", StringComparison.OrdinalIgnoreCase))
                {
                    var rotRate = ReadRawDistVector(mod, "RotationRateAmount", Vector3.Zero);
                    if (MathF.Abs(rotRate.Mean.Z) > 1e-3f)
                        orbitRadPerSec = rotRate.Mean.Z * MathF.Tau;
                }
                else if (t.Contains("ParticleModuleLight", StringComparison.OrdinalIgnoreCase))
                {
                    hasLight = true;
                    var col = ReadRawDistVector(mod, "ColorScaleOverLife", Vector3.One);
                    var br = ReadRawDistFloat(mod, "BrightnessOverLife", 1f);
                    var rad = ReadRawDistFloat(mod, "RadiusScale", 1f);
                    lightColor = col.Mean;
                    lightBrightness = br.Mean;
                    lightRadius = Math.Max(10f, 200f * rad.Mean);
                }
                else if (t.Contains("ParticleModuleParameterDynamic", StringComparison.OrdinalIgnoreCase))
                {
                    if (mod.TryGetValue(out FStructFallback[] dynParams, "DynamicParams") && dynParams is { Length: > 0 })
                    {
                        if (dynParams.Length >= 1 && dynParams[0] is { } p0)
                        {
                            var d0 = ReadRawDistFloat(p0, "ParamValue", 0f);
                            dynParam1Keys = d0.Samples;
                        }
                        if (dynParams.Length >= 2 && dynParams[1] is { } p1)
                        {
                            var d1 = ReadRawDistFloat(p1, "ParamValue", 0f);
                            dynParam2Keys = d1.Samples;
                        }
                    }
                }
            }

            if (spawnRate <= 0f && !isBurst)
                spawnRate = peakActive / MathF.Max(0.1f, lifetime);
            var effMax = Math.Max(peakActive, isBurst ? Math.Max(1, burstCount) : (int)MathF.Ceiling(spawnRate * lifetime));
            var matJson = EnsureMat(uMat);

            // Compose final color curve (multiply ColorOverLife by ColorScaleOverLife when both exist)
            var finalColorKeys = new List<float[]>();
            if (colorCurveKeys.Count > 0 || scaleRgbKeys.Count > 0 || alphaKeys.Count > 0)
            {
                var n = Math.Max(Math.Max(colorCurveKeys.Count, scaleRgbKeys.Count), Math.Max(alphaKeys.Count, 2));
                for (var k = 0; k < n; k++)
                {
                    var tm = n > 1 ? (float)k / (n - 1) : 0f;
                    var baseCol = colorCurveKeys.Count > 0
                        ? EvalVec4Samples(colorCurveKeys, tm, startColor)
                        : startColor;
                    var rgbS = scaleRgbKeys.Count > 0 ? EvalVecSamples(scaleRgbKeys, tm, Vector3.One) : Vector3.One;
                    var aS = alphaKeys.Count > 0 ? EvalFloatSamples(alphaKeys, tm, 1f) : 1f;
                    finalColorKeys.Add([tm, baseCol.X * rgbS.X, baseCol.Y * rgbS.Y, baseCol.Z * rgbS.Z, baseCol.W * aS]);
                }
            }

            var scaleKeysArr = sizeMulKeys.Select(s => new[] { s.Time, s.Scale.X, s.Scale.Y, s.Scale.Z }).ToArray();
            var sizeKeysArr = sizeMulKeys.Select(s => new[] { s.Time, (s.Scale.X + s.Scale.Y) * 0.5f }).ToArray();
            var sizeKeysXYArr = sizeMulKeys.Select(s => new[] { s.Time, s.Scale.X, s.Scale.Y }).ToArray();
            var velKeysArr = velOverLifeKeys.Select(v => new[] { v.Time, v.Vel.X, v.Vel.Y, v.Vel.Z }).ToArray();
            var initQuat = Quaternion.CreateFromYawPitchRoll(
                initRotEuler.Y * MathF.PI / 180f,
                initRotEuler.X * MathF.PI / 180f,
                initRotEuler.Z * MathF.PI / 180f);

            var motionMode = MathF.Abs(orbitRadPerSec) > 0.05f ? "Vortex"
                : (initVelMean.LengthSquared() > 1f || initVelSpread.LengthSquared() > 1f || MathF.Abs(radialSpeed) > 1f || MathF.Abs(gravityZ) > 1f)
                    ? "Physics"
                    : (velKeysArr.Length > 0 ? "BulkPath" : "Static");

            var baked = new
            {
                Model = "Displacement",
                MotionMode = motionMode,
                RadialMode = MathF.Abs(radialSpeed) > 1f ? "Constant" : "None",
                Lifetime = lifetime,
                SpawnRate = Math.Max(0.1f, spawnRate),
                IsBurst = isBurst,
                BurstCount = isBurst ? Math.Max(1, burstCount) : 0,
                LoopDuration = loops > 0 ? duration : MathF.Max(duration, lifetime),
                MaxParticles = effMax,
                SampleCount = effMax,
                Center = new[] { spawnCenter.X, spawnCenter.Y, spawnCenter.Z },
                SizeJitter = 0f,
                Orientation = isMesh && initRotEuler.LengthSquared() > 0.1f ? new[] { initQuat.X, initQuat.Y, initQuat.Z, initQuat.W } : null,
                InitialColor = new[] { startColor.X, startColor.Y, startColor.Z, startColor.W },
                InitialSize = new[] { startSize.X, startSize.Y, startSize.Z },
                OrbitRadPerSec = orbitRadPerSec,
                TangentialSpeed = orbitRadPerSec * Math.Max(10f, spawnRadius),
                RadialSpeed = radialSpeed,
                SpeedRms = initVelMean.Length(),
                SpeedSpread = initVelSpread.Length(),
                InitialVelMean = new[] { initVelMean.X, initVelMean.Y, initVelMean.Z },
                InitialVelSpread = new[] { initVelSpread.X, initVelSpread.Y, initVelSpread.Z },
                Drag = drag,
                GravityZ = gravityZ,
                NoiseStrength = 0f,
                AngularVelocityDeg = new[] { angVelDeg.X, angVelDeg.Y, angVelDeg.Z },
                SpriteRotationRateDeg = sprRotRateDeg,
                SpawnShape = spawnShape,
                SpawnCenter = new[] { spawnCenter.X, spawnCenter.Y, spawnCenter.Z },
                SpawnSize = new[] { spawnSize.X, spawnSize.Y, spawnSize.Z },
                SpawnRadius = spawnRadius,
                SpawnInnerRadius = 0f,
                SpawnHeight = spawnHeight,
                VelocityKeys = velKeysArr,
                ScaleKeys = isMesh ? scaleKeysArr : Array.Empty<float[]>(),
                SizeKeys = !isMesh ? sizeKeysArr : Array.Empty<float[]>(),
                SizeKeysXY = !isMesh ? sizeKeysXYArr : Array.Empty<float[]>(),
                ColorKeys = finalColorKeys.ToArray(),
                DynParamKeys = Array.Empty<float[]>(),
            };

            object? colorCurveObj = finalColorKeys.Count > 0
                ? new { Name = "ColorOverLife", Keys = finalColorKeys.Select(k => new { Time = k[0], R = k[1], G = k[2], B = k[3], A = k[4] }).ToArray() }
                : null;
            object? scaleCurveObj = sizeMulKeys.Count > 0
                ? new { Name = "SizeOverLife", Keys = sizeMulKeys.Select(k => new { Time = k.Time, Value = (k.Scale.X + k.Scale.Y + k.Scale.Z) / 3f }).ToArray() }
                : null;
            object? alphaCurveObj = alphaKeys.Count > 0
                ? new { Name = "AlphaOverLife", Keys = alphaKeys.Select(k => new { Time = k.Time, Value = k.Value }).ToArray() }
                : null;
            object? dyn1Obj = dynParam1Keys.Count > 0
                ? new { Name = "DynParam1", Keys = dynParam1Keys.Select(k => new { Time = k.Time, Value = k.Value }).ToArray() }
                : null;
            object? dyn2Obj = dynParam2Keys.Count > 0
                ? new { Name = "DynParam2", Keys = dynParam2Keys.Select(k => new { Time = k.Time, Value = k.Value }).ToArray() }
                : null;

            if (isMesh && meshAsset is not null)
            {
                var mKey = meshAsset.GetPathName();
                if (!exportedMeshes.TryGetValue(mKey, out var meshJson))
                {
                    var mDir = Path.Combine(meshesDir, SanitizeName(meshAsset.Name));
                    Directory.CreateDirectory(mDir);
                    meshJson = WriteStaticMeshFiles(meshAsset, mDir, matsDir, exportedMats);
                    exportedMeshes[mKey] = meshJson;
                }
                meshList.Add(new
                {
                    EmitterName = emitterName,
                    Enabled = true,
                    LocalSpace = localSpace,
                    MaxParticles = effMax,
                    SpawnRate = Math.Max(0.1f, spawnRate),
                    Lifetime = lifetime,
                    Scale = new[] { startSize.X, startSize.Y, startSize.Z },
                    ScaleMultiplier = 1f,
                    RotationEuler = new[] { initRotEuler.X, initRotEuler.Y, initRotEuler.Z },
                    SpinSpeedEuler = new[] { angVelDeg.X, angVelDeg.Y, angVelDeg.Z },
                    TravelVector = new[] { initVelMean.X * lifetime, initVelMean.Y * lifetime, initVelMean.Z * lifetime },
                    Color = new[] { startColor.X, startColor.Y, startColor.Z, startColor.W },
                    VelAvg = new[] { initVelMean.X, initVelMean.Y, initVelMean.Z },
                    GravityZ = gravityZ,
                    BoxSize = new[] { spawnSize.X, spawnSize.Y, spawnSize.Z },
                    BoxCenter = new[] { spawnCenter.X, spawnCenter.Y, spawnCenter.Z },
                    HasExplicitSimData = true,
                    ColorCurve = colorCurveObj,
                    ScaleCurve = scaleCurveObj,
                    AlphaCurve = alphaCurveObj,
                    DynamicParam1Curve = dyn1Obj,
                    DynamicParam2Curve = dyn2Obj,
                    Baked = baked,
                    MeshName = meshAsset.Name,
                    MeshJson = meshJson,
                    MaterialName = uMat?.Name,
                    MaterialJson = matJson
                });
            }
            else
            {
                spriteList.Add(new
                {
                    EmitterName = emitterName,
                    Enabled = true,
                    LocalSpace = localSpace,
                    MaxParticles = effMax,
                    SpawnRate = Math.Max(0.1f, spawnRate),
                    Lifetime = lifetime,
                    SpriteSize = new[] { Math.Max(1f, startSize.X), Math.Max(1f, startSize.Y) },
                    SizeMultiplier = 1f,
                    Color = new[] { startColor.X, startColor.Y, startColor.Z, startColor.W },
                    ColorBrightness = 1f,
                    AlphaMultiplier = 1f,
                    SpawnRadius = spawnRadius,
                    InnerRadius = 0f,
                    VortexSpeed = orbitRadPerSec * Math.Max(10f, spawnRadius),
                    VerticalLineLength = spawnHeight,
                    VerticalOffsetZ = 0f,
                    TurbulenceStrength = 0f,
                    OriginOffset = new[] { spawnCenter.X, spawnCenter.Y, spawnCenter.Z },
                    BoxSize = new[] { spawnSize.X, spawnSize.Y, spawnSize.Z },
                    BoxCenter = new[] { spawnCenter.X, spawnCenter.Y, spawnCenter.Z },
                    VelAvg = new[] { initVelMean.X, initVelMean.Y, initVelMean.Z },
                    SpriteRotation = 0f,
                    VelocitySpeed = initVelMean.Length(),
                    GravityZ = gravityZ,
                    TimeScale = 1f,
                    IsRibbon = isRibbon,
                    RibbonWidth = startSize.X,
                    SubImageBlend = subH * subV > 1,
                    HasExplicitSimData = true,
                    IsGpuCompute = isGpu,
                    PivotInUVSpace = new[] { 0.5f, 0.5f },
                    SubImageSize = new[] { (float)subH, (float)subV },
                    ColorCurve = colorCurveObj,
                    ScaleCurve = scaleCurveObj,
                    AlphaCurve = alphaCurveObj,
                    DynamicParam1Curve = dyn1Obj,
                    DynamicParam2Curve = dyn2Obj,
                    Baked = baked,
                    MaterialName = uMat?.Name,
                    MaterialJson = matJson
                });
            }

            if (hasLight)
            {
                lightList.Add(new
                {
                    EmitterName = $"{emitterName}_Light",
                    Enabled = true,
                    Color = new[] { lightColor.X, lightColor.Y, lightColor.Z, 1f },
                    Brightness = lightBrightness,
                    Radius = lightRadius,
                    Lifetime = lifetime,
                    SpawnRate = Math.Max(0.1f, spawnRate)
                });
            }
        }

        var payload = new
        {
            psObj.Name,
            ClassName = psObj.ExportType,
            SourceType = "Cascade",
            PackagePath = GetPakPackagePath(psObj),
            SpriteEmitters = spriteList,
            MeshEmitters = meshList,
            LightEmitters = lightList,
            DiscoveredEmitters = spriteList.Count + meshList.Count + lightList.Count
        };
        File.WriteAllText(niagaraJsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        return niagaraJsonPath;
    }

    private sealed record DistFloat(float Mean, float Spread, List<(float Time, float Value)> Samples);
    private sealed record DistVec(Vector3 Mean, Vector3 Spread, List<(float Time, Vector3 Scale)> Samples);

    private static bool TryLoadCascadeObj(FPackageIndex idx, out UObject? obj)
    {
        obj = null;
        try { return idx.TryLoad(out obj) && obj is not null; }
        catch { return false; }
    }

    private static UObject? LoadCascadePropObj(UObject owner, string propName)
    {
        if (owner.TryGetValue(out FPackageIndex idx, propName) && idx is { IsNull: false } && TryLoadCascadeObj(idx, out var o))
            return o;
        return null;
    }

    private static DistFloat ReadRawDistFloat(IPropertyHolder holder, string propName, float fallback)
    {
        if (!holder.TryGetValue(out FStructFallback dist, propName) || dist is null)
            return new DistFloat(fallback, 0f, []);

        var samples = new List<(float Time, float Value)>();
        var minV = dist.GetOrDefault("MinValue", fallback);
        var maxV = dist.GetOrDefault("MaxValue", minV);

        if (dist.TryGetValue(out FStructFallback table, "Table") && table is not null &&
            table.TryGetValue(out float[] values, "Values") && values is { Length: > 0 })
        {
            var entryCount = Math.Max(1, table.GetOrDefault("EntryCount", 1));
            var entryStride = Math.Max(1, table.GetOrDefault("EntryStride", 1));
            if (entryCount > 1 && values.Length >= entryCount * entryStride)
            {
                for (var i = 0; i < entryCount; i++)
                {
                    var tm = (float)i / (entryCount - 1);
                    var v0 = values[i * entryStride];
                    var v1 = entryStride >= 2 ? values[i * entryStride + 1] : v0;
                    samples.Add((tm, (v0 + v1) * 0.5f));
                }
                return new DistFloat(samples.Average(s => s.Value), MathF.Abs(maxV - minV) * 0.5f, samples);
            }
            if (values.Length >= 2)
                return new DistFloat((values[0] + values[1]) * 0.5f, MathF.Abs(values[1] - values[0]) * 0.5f, samples);
            return new DistFloat(values[0], 0f, samples);
        }

        if (dist.TryGetValue(out FPackageIndex distIdx, "Distribution") && distIdx is { IsNull: false } && TryLoadCascadeObj(distIdx, out var dObj) && dObj is not null)
        {
            if (dObj.TryGetValue(out float cVal, "Constant"))
                return new DistFloat(cVal, 0f, samples);
            if (dObj.TryGetValue(out float dMin, "Min") && dObj.TryGetValue(out float dMax, "Max"))
                return new DistFloat((dMin + dMax) * 0.5f, MathF.Abs(dMax - dMin) * 0.5f, samples);
            if (dObj.TryGetValue(out FStructFallback cc, "ConstantCurve") && cc is not null &&
                cc.TryGetValue(out FStructFallback[] pts, "Points") && pts is { Length: > 0 })
            {
                foreach (var p in pts)
                    if (p is not null) samples.Add((Math.Clamp(p.GetOrDefault("InVal", 0f), 0f, 1f), p.GetOrDefault("OutVal", fallback)));
                if (samples.Count > 0)
                    return new DistFloat(samples.Average(s => s.Value), 0f, samples);
            }
        }
        return new DistFloat((minV + maxV) * 0.5f, MathF.Abs(maxV - minV) * 0.5f, samples);
    }

    private static DistVec ReadRawDistVector(IPropertyHolder holder, string propName, Vector3 fallback)
    {
        if (!holder.TryGetValue(out FStructFallback dist, propName) || dist is null)
            return new DistVec(fallback, Vector3.Zero, []);

        var samples = new List<(float Time, Vector3 Scale)>();
        var minV = dist.GetOrDefault("MinValue", fallback.X);
        var maxV = dist.GetOrDefault("MaxValue", minV);

        if (dist.TryGetValue(out FStructFallback table, "Table") && table is not null &&
            table.TryGetValue(out float[] values, "Values") && values is { Length: >= 3 })
        {
            var entryCount = Math.Max(1, table.GetOrDefault("EntryCount", 1));
            var entryStride = Math.Max(3, table.GetOrDefault("EntryStride", 3));
            if (entryCount > 1 && values.Length >= entryCount * entryStride)
            {
                for (var i = 0; i < entryCount; i++)
                {
                    var tm = (float)i / (entryCount - 1);
                    var o = i * entryStride;
                    var a = new Vector3(values[o], values[o + 1], values[o + 2]);
                    var b = entryStride >= 6 ? new Vector3(values[o + 3], values[o + 4], values[o + 5]) : a;
                    samples.Add((tm, (a + b) * 0.5f));
                }
                var avg = samples.Aggregate(Vector3.Zero, (acc, s) => acc + s.Scale) / samples.Count;
                return new DistVec(avg, Vector3.Zero, samples);
            }
            var subEntryStride = table.GetOrDefault("SubEntryStride", 0);
            if ((entryStride >= 6 || (entryCount == 1 && subEntryStride >= 3)) && values.Length >= 6)
            {
                var a = new Vector3(values[0], values[1], values[2]);
                var b = new Vector3(values[3], values[4], values[5]);
                return new DistVec((a + b) * 0.5f, Vector3.Abs(b - a) * 0.5f, samples);
            }
            return new DistVec(new Vector3(values[0], values[1], values[2]), Vector3.Zero, samples);
        }

        if (dist.TryGetValue(out FPackageIndex distIdx, "Distribution") && distIdx is { IsNull: false } && TryLoadCascadeObj(distIdx, out var dObj) && dObj is not null)
        {
            if (dObj.TryGetValue(out FVector cVec, "Constant"))
                return new DistVec(new Vector3(cVec.X, cVec.Y, cVec.Z), Vector3.Zero, samples);
            if (dObj.TryGetValue(out FVector dMin, "Min") && dObj.TryGetValue(out FVector dMax, "Max"))
            {
                var a = new Vector3(dMin.X, dMin.Y, dMin.Z);
                var b = new Vector3(dMax.X, dMax.Y, dMax.Z);
                return new DistVec((a + b) * 0.5f, Vector3.Abs(b - a) * 0.5f, samples);
            }
            if (dObj.TryGetValue(out FStructFallback cc, "ConstantCurve") && cc is not null &&
                cc.TryGetValue(out FStructFallback[] pts, "Points") && pts is { Length: > 0 })
            {
                foreach (var p in pts)
                {
                    if (p is null) continue;
                    var ov = p.GetOrDefault("OutVal", FVector.ZeroVector);
                    samples.Add((Math.Clamp(p.GetOrDefault("InVal", 0f), 0f, 1f), new Vector3(ov.X, ov.Y, ov.Z)));
                }
                if (samples.Count > 0)
                {
                    var avg = samples.Aggregate(Vector3.Zero, (acc, s) => acc + s.Scale) / samples.Count;
                    return new DistVec(avg, Vector3.Zero, samples);
                }
            }
        }
        return new DistVec(new Vector3((minV + maxV) * 0.5f), new Vector3(MathF.Abs(maxV - minV) * 0.5f), samples);
    }

    private static float EvalFloatSamples(List<(float Time, float Value)> keys, float t, float fallback)
    {
        if (keys.Count == 0) return fallback;
        if (t <= keys[0].Time) return keys[0].Value;
        if (t >= keys[^1].Time) return keys[^1].Value;
        for (var i = 0; i < keys.Count - 1; i++)
        {
            if (t >= keys[i].Time && t <= keys[i + 1].Time)
            {
                var dt = MathF.Max(1e-5f, keys[i + 1].Time - keys[i].Time);
                return keys[i].Value + (keys[i + 1].Value - keys[i].Value) * ((t - keys[i].Time) / dt);
            }
        }
        return fallback;
    }

    private static Vector3 EvalVecSamples(List<(float Time, Vector3 Scale)> keys, float t, Vector3 fallback)
    {
        if (keys.Count == 0) return fallback;
        if (t <= keys[0].Time) return keys[0].Scale;
        if (t >= keys[^1].Time) return keys[^1].Scale;
        for (var i = 0; i < keys.Count - 1; i++)
        {
            if (t >= keys[i].Time && t <= keys[i + 1].Time)
            {
                var dt = MathF.Max(1e-5f, keys[i + 1].Time - keys[i].Time);
                return Vector3.Lerp(keys[i].Scale, keys[i + 1].Scale, (t - keys[i].Time) / dt);
            }
        }
        return fallback;
    }

    private static Vector4 EvalVec4Samples(List<(float Time, Vector4 Color)> keys, float t, Vector4 fallback)
    {
        if (keys.Count == 0) return fallback;
        if (t <= keys[0].Time) return keys[0].Color;
        if (t >= keys[^1].Time) return keys[^1].Color;
        for (var i = 0; i < keys.Count - 1; i++)
        {
            if (t >= keys[i].Time && t <= keys[i + 1].Time)
            {
                var dt = MathF.Max(1e-5f, keys[i + 1].Time - keys[i].Time);
                return Vector4.Lerp(keys[i].Color, keys[i + 1].Color, (t - keys[i].Time) / dt);
            }
        }
        return fallback;
    }
}
