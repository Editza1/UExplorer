using System.Numerics;
using UExplorer.Scene;

namespace UExplorer.Export;

/// <summary>
/// Bakes what UExplorer's own Niagara renderer shows (the cooked VectorVM simulation) into a compact per-age motion description
/// that the UE 5 importer can reproduce accurately with native Niagara modules.
///
/// The cooked simulation is run on a private clone, warmed up into steady state, and sampled at 60 Hz (recording every other
/// frame at 30 Hz). Particles are tracked across frames by Particles.UniqueID (nearest-neighbor fallback only when UniqueID is
/// absent), and velocity is read directly from Particles.Velocity (or UID-tracked dP/dt — never finite-differenced from
/// MeanPosition(age), which creates fake spikes across sparse age bins).
/// </summary>
public static class NiagaraMotionBaker
{
    public const int Bins = 16;
    private const float SampleDt = 1f / 60f;

    public sealed class BakedMotion
    {
        public string Model { get; set; } = "Displacement";
        public string MotionMode { get; set; } = "Static";
        public string RadialMode { get; set; } = "None";
        public float Lifetime { get; set; }
        public float SpawnRate { get; set; }
        public bool IsBurst { get; set; }
        public int BurstCount { get; set; }
        public float LoopDuration { get; set; }
        public int MaxParticles { get; set; }
        public int SampleCount { get; set; }
        public float[] Center { get; set; } = new float[3];
        public float SizeJitter { get; set; }
        public float[]? Orientation { get; set; }
        public float[] InitialColor { get; set; } = [1, 1, 1, 1];
        public float[] InitialSize { get; set; } = [1, 1, 1];

        /// <summary>Average orbit speed around the emitter Z axis (rad/s).</summary>
        public float OrbitRadPerSec { get; set; }
        /// <summary>Average XY tangential speed around Center (cm/s).</summary>
        public float TangentialSpeed { get; set; }
        /// <summary>Initial outward (+) / inward (-) radial speed (cm/s).</summary>
        public float RadialSpeed { get; set; }
        /// <summary>[NormalizedAge, radialSpeed] radial velocity curve (cm/s).</summary>
        public float[][] RadialSpeedKeys { get; set; } = [];

        /// <summary>Real per-particle speed RMS and spread around the per-age mean velocity (cm/s).</summary>
        public float SpeedRms { get; set; }
        public float SpeedSpread { get; set; }
        public float[] InitialVelMean { get; set; } = new float[3];
        public float[] InitialVelSpread { get; set; } = new float[3];

        /// <summary>Fitted forces from UID-tracked (v, dv/dt) pairs. Zero when not supported by the data.</summary>
        public float Drag { get; set; }
        public float GravityZ { get; set; }
        public float NoiseStrength { get; set; }

        /// <summary>Tracked mesh angular velocity (deg/s) and sprite rotation rate (deg/s).</summary>
        public float[] AngularVelocityDeg { get; set; } = new float[3];
        public float SpriteRotationRateDeg { get; set; }

        /// <summary>Spawn distribution of the youngest particles: "Box" or "Cylinder".</summary>
        public string SpawnShape { get; set; } = "Box";
        public float[] SpawnCenter { get; set; } = new float[3];
        public float[] SpawnSize { get; set; } = new float[3];
        public float SpawnRadius { get; set; }
        public float SpawnInnerRadius { get; set; }
        public float SpawnHeight { get; set; }

        /// <summary>[NormalizedAge, X, Y, Z] real mean velocity in cm/s (simulation space).</summary>
        public float[][] VelocityKeys { get; set; } = [];
        /// <summary>[NormalizedAge, X, Y, Z] mesh scale relative to InitialSize.</summary>
        public float[][] ScaleKeys { get; set; } = [];
        /// <summary>[NormalizedAge, factor] uniform sprite size relative to InitialSize.X.</summary>
        public float[][] SizeKeys { get; set; } = [];
        /// <summary>[NormalizedAge, sx, sy] 2D sprite size relative to InitialSize.XY.</summary>
        public float[][] SizeKeysXY { get; set; } = [];
        /// <summary>[NormalizedAge, R, G, B, A].</summary>
        public float[][] ColorKeys { get; set; } = [];
        /// <summary>[NormalizedAge, X, Y, Z, W] DynamicMaterialParameter.</summary>
        public float[][] DynParamKeys { get; set; } = [];

        // Diagnostics
        public float[][] MeanPosition { get; set; } = [];
        public float[] MeanRadius { get; set; } = [];
        public float[] Angle { get; set; } = [];
        public bool UsedRealVelocity { get; set; }
        public int UidMatchCount { get; set; }
    }

    private readonly record struct Sample(
        float Age,
        Vector3 Pos,
        Vector3 Vel,
        Vector3 Scale,
        Vector2 Size,
        Vector4 Color,
        Vector4 Dyn,
        Quaternion Rot,
        float SpriteRot);

    private readonly record struct MatchedPair(
        NiagaraSimulatedParticle Prev,
        NiagaraSimulatedParticle Cur,
        Vector3 TrackedVel,
        float Dt);

    public static BakedMotion? Bake(NiagaraAsset asset, NiagaraEmitterVmSimulation? template, bool isMesh, float descLifetime,
        Vector3 positionOffset, float sizeMultiplier)
    {
        if (template is null || !template.HasVmPrograms)
            return null;

        NiagaraEmitterVmSimulation sim;
        try
        {
            sim = asset.SystemSimulation is { } sys ? sys.Clone().GetClonedSim(template) ?? template.Clone(true) : template.Clone(true);
        }
        catch
        {
            return null;
        }

        var life = MathF.Max(0.1f, MathF.Max(descLifetime, template.Lifetime));
        var warmupSteps = (int) Math.Clamp(MathF.Ceiling(life * 2.5f / SampleDt), 60, 900);
        var recordSteps = (int) Math.Clamp(MathF.Ceiling(MathF.Max(life * 2f, 2f) / SampleDt), 120, 600);

        var frames = new List<NiagaraSimulatedParticle[]>();
        var frameTimes = new List<float>();
        var spawnEvents = new List<(float Time, int Count)>();
        var prevUidSet = new HashSet<int>();
        var hasNonZeroUid = false;
        var hasNonZeroVelAttr = 0;
        var totalRawParticles = 0;
        var t = 0f;
        long liveSum = 0;
        var liveFrames = 0;

        try
        {
            sim.TrySimulate(t, out _);
            for (var s = 0; s < warmupSteps; s++)
            {
                t += SampleDt;
                sim.TrySimulate(t, out _);
            }
            for (var s = 0; s < recordSteps; s++)
            {
                t += SampleDt;
                if (!sim.TrySimulate(t, out var parts) || parts.Length == 0)
                    continue;
                liveSum += parts.Length;
                liveFrames++;
                if (s % 2 != 0)
                    continue;
                var copy = (NiagaraSimulatedParticle[]) parts.Clone();
                frames.Add(copy);
                frameTimes.Add(t);

                var newThisFrame = 0;
                var curUidSet = new HashSet<int>(copy.Length);
                foreach (var p in copy)
                {
                    if (!IsValidVec3(p.Position)) continue;
                    totalRawParticles++;
                    if (p.UniqueId != 0) hasNonZeroUid = true;
                    if (IsValidVec3(p.Velocity) && p.Velocity.LengthSquared() > 1e-4f) hasNonZeroVelAttr++;
                    if (p.UniqueId != 0)
                    {
                        curUidSet.Add(p.UniqueId);
                        if (frames.Count > 1 && !prevUidSet.Contains(p.UniqueId))
                            newThisFrame++;
                    }
                    else if (frames.Count > 1 && p.NormalizedAge < 0.08f)
                    {
                        newThisFrame++;
                    }
                }
                if (newThisFrame > 0)
                    spawnEvents.Add((t, newThisFrame));
                prevUidSet = curUidSet;
            }
        }
        catch
        {
            return null;
        }

        if (frames.Count < 2 || liveFrames == 0 || totalRawParticles < 4)
            return null;

        // Match particles across consecutive recorded frames by UniqueID (nearest-neighbor fallback only if UIDs unavailable).
        var pairs = new List<MatchedPair>(2048);
        var uidMatches = 0;
        var trackedVelByFrameIdx = new Dictionary<(int Frame, int Index), Vector3>();

        for (var f = 1; f < frames.Count && f < 180; f++)
        {
            var prev = frames[f - 1];
            var cur = frames[f];
            var dt = MathF.Max(SampleDt, frameTimes[f] - frameTimes[f - 1]);
            if (dt > 0.25f) continue;

            if (hasNonZeroUid)
            {
                var prevById = new Dictionary<int, NiagaraSimulatedParticle>(prev.Length);
                foreach (var pa in prev)
                {
                    if (pa.UniqueId != 0 && IsValidVec3(pa.Position))
                        prevById.TryAdd(pa.UniqueId, pa);
                }
                for (var ci = 0; ci < cur.Length; ci++)
                {
                    var pb = cur[ci];
                    if (pb.UniqueId == 0 || !IsValidVec3(pb.Position)) continue;
                    if (!prevById.TryGetValue(pb.UniqueId, out var pa)) continue;
                    var da = pb.NormalizedAge - pa.NormalizedAge;
                    if (da < -0.01f || da > 0.5f) continue;
                    var tv = (pb.Position - pa.Position) / dt;
                    if (!IsValidVec3(tv) || tv.Length() > 5e4f) continue;
                    pairs.Add(new MatchedPair(pa, pb, tv, dt));
                    trackedVelByFrameIdx[(f, ci)] = tv;
                    uidMatches++;
                }
            }
            else if (f < 90)
            {
                for (var ci = 0; ci < cur.Length; ci++)
                {
                    var pb = cur[ci];
                    if (pb.NormalizedAge < 0.02f || !IsValidVec3(pb.Position)) continue;
                    var best = -1;
                    var bestD = float.MaxValue;
                    for (var i = 0; i < prev.Length; i++)
                    {
                        var pa = prev[i];
                        if (!IsValidVec3(pa.Position)) continue;
                        var da = pb.NormalizedAge - pa.NormalizedAge;
                        if (da <= 0f || da > 0.5f) continue;
                        var d = Vector3.DistanceSquared(pa.Position, pb.Position) + da * da * 1e4f;
                        if (d < bestD) { bestD = d; best = i; }
                    }
                    if (best < 0) continue;
                    var a = prev[best];
                    var tv = (pb.Position - a.Position) / dt;
                    if (!IsValidVec3(tv) || tv.Length() > 5e3f) continue;
                    pairs.Add(new MatchedPair(a, pb, tv, dt));
                    trackedVelByFrameIdx[(f, ci)] = tv;
                }
            }
        }

        var useVelAttr = hasNonZeroVelAttr >= Math.Max(4, totalRawParticles / 10);

        // Accurate lifetime: prefer explicit finite particle Lifetime attribute, else UID-tracked dNormalizedAge/dt.
        var explicitLives = new List<float>();
        var ageRates = new List<float>();
        foreach (var frame in frames)
        {
            foreach (var p in frame)
                if (float.IsFinite(p.Lifetime) && p.Lifetime is >= 0.05f and <= 120f)
                    explicitLives.Add(p.Lifetime);
        }
        foreach (var pair in pairs)
        {
            var da = pair.Cur.NormalizedAge - pair.Prev.NormalizedAge;
            if (da > 1e-4f && da < 0.5f)
                ageRates.Add(da / pair.Dt);
        }
        if (explicitLives.Count >= 8)
        {
            explicitLives.Sort();
            life = Math.Clamp(explicitLives[explicitLives.Count / 2], 0.05f, 120f);
        }
        else if (ageRates.Count >= 8)
        {
            ageRates.Sort();
            var rate = ageRates[ageRates.Count / 2];
            if (rate > 1e-3f)
                life = Math.Clamp(1f / rate, 0.05f, 120f);
        }

        // Build unified samples using real Velocity (or tracked dP/dt).
        var samples = new List<Sample>(totalRawParticles);
        for (var f = 0; f < frames.Count; f++)
        {
            var cur = frames[f];
            for (var ci = 0; ci < cur.Length; ci++)
            {
                var p = cur[ci];
                if (!IsValidVec3(p.Position)) continue;
                var v = useVelAttr && IsValidVec3(p.Velocity)
                    ? p.Velocity
                    : (trackedVelByFrameIdx.TryGetValue((f, ci), out var tv) ? tv : Vector3.Zero);
                if (!IsValidVec3(v) || v.Length() > 5e4f) v = Vector3.Zero;
                var spriteSz = new Vector2(
                    float.IsFinite(p.SpriteSize.X) ? p.SpriteSize.X : 0f,
                    float.IsFinite(p.SpriteSize.Y) ? p.SpriteSize.Y : 0f) * sizeMultiplier;
                samples.Add(new Sample(
                    Math.Clamp(float.IsFinite(p.NormalizedAge) ? p.NormalizedAge : 0f, 0f, 1f),
                    p.Position + positionOffset,
                    v,
                    IsValidVec3(p.Scale) ? p.Scale : Vector3.One,
                    spriteSz,
                    IsValidVec4(p.Color) ? p.Color : Vector4.One,
                    IsValidVec4(p.DynamicMaterialParameter) ? p.DynamicMaterialParameter : Vector4.One,
                    IsValidQuat(p.MeshOrientation) ? Quaternion.Normalize(p.MeshOrientation) : Quaternion.Identity,
                    float.IsFinite(p.SpriteRotation) ? p.SpriteRotation : 0f));
            }
        }

        if (samples.Count < 4)
            return null;

        // Spawn center from the youngest particles (preferred origin for radial/vortex decomposition).
        var young = samples.Where(sm => BinOf(sm.Age) <= 1).ToList();
        if (young.Count < 4) young = samples.OrderBy(sm => sm.Age).Take(Math.Max(4, samples.Count / 5)).ToList();
        var youngPosMean = Vector3.Zero;
        foreach (var s in young) youngPosMean += s.Pos;
        youngPosMean /= young.Count;

        var allPosMean = Vector3.Zero;
        foreach (var s in samples) allPosMean += s.Pos;
        allPosMean /= samples.Count;

        var center2 = new Vector2(youngPosMean.X, youngPosMean.Y);
        var spawnCenter3 = youngPosMean;

        // Per-age statistics
        var cnt = new int[Bins];
        var pos = new Vector3[Bins];
        var vel = new Vector3[Bins];
        var scale = new Vector3[Bins];
        var size = new Vector2[Bins];
        var color = new Vector4[Bins];
        var dyn = new Vector4[Bins];
        var rSum = new float[Bins];
        var rSq = new float[Bins];
        var vRadSum = new float[Bins];
        var vRadCnt = new int[Bins];
        var vTanSum = new float[Bins];
        var vTanSq = new float[Bins];
        var vSphSum = new float[Bins];
        var vSphCnt = new int[Bins];

        foreach (var s in samples)
        {
            var b = BinOf(s.Age);
            cnt[b]++;
            pos[b] += s.Pos;
            vel[b] += s.Vel;
            scale[b] += s.Scale;
            size[b] += s.Size;
            color[b] += s.Color;
            dyn[b] += s.Dyn;

            var rVec = new Vector2(s.Pos.X, s.Pos.Y) - center2;
            var r = rVec.Length();
            rSum[b] += r;
            rSq[b] += r * r;
            if (r > 1f)
            {
                var rHat = rVec / r;
                var tHat = new Vector2(-rHat.Y, rHat.X);
                var v2 = new Vector2(s.Vel.X, s.Vel.Y);
                vRadSum[b] += Vector2.Dot(v2, rHat);
                var vt = Vector2.Dot(v2, tHat);
                vTanSum[b] += vt;
                vTanSq[b] += vt * vt;
                vRadCnt[b]++;
            }

            var dVec = s.Pos - spawnCenter3;
            var d = dVec.Length();
            if (d > 1f)
            {
                vSphSum[b] += Vector3.Dot(s.Vel, dVec / d);
                vSphCnt[b]++;
            }
        }

        var meanR = new float[Bins];
        var stdR = new float[Bins];
        var meanVRad = new float[Bins];
        var meanVTan = new float[Bins];
        var meanVSph = new float[Bins];
        for (var b = 0; b < Bins; b++)
        {
            if (cnt[b] > 0)
            {
                var inv = 1f / cnt[b];
                pos[b] *= inv;
                vel[b] *= inv;
                scale[b] *= inv;
                size[b] *= inv;
                color[b] *= inv;
                dyn[b] *= inv;
                meanR[b] = rSum[b] * inv;
                stdR[b] = MathF.Sqrt(MathF.Max(0f, rSq[b] * inv - meanR[b] * meanR[b]));
            }
            if (vRadCnt[b] > 0)
            {
                meanVRad[b] = vRadSum[b] / vRadCnt[b];
                meanVTan[b] = vTanSum[b] / vRadCnt[b];
            }
            if (vSphCnt[b] > 0)
                meanVSph[b] = vSphSum[b] / vSphCnt[b];
        }
        FillGaps(cnt, pos); FillGaps(cnt, vel); FillGaps(cnt, scale); FillGaps(cnt, size);
        FillGaps(cnt, color); FillGaps(cnt, dyn); FillGaps(cnt, meanR); FillGaps(cnt, stdR);
        FillGaps(vRadCnt, meanVRad); FillGaps(vRadCnt, meanVTan); FillGaps(vSphCnt, meanVSph);

        // Compute speed RMS, bulk mean speed, and spread around per-age mean velocity.
        double spdSqSum = 0, spreadSqSum = 0, vTanAllSum = 0, vTanAllSq = 0;
        double vRad0Sum = 0, vRad0Sq = 0, vSph0Sum = 0, vSph0Sq = 0;
        var vTanAllCnt = 0;
        var vRad0Cnt = 0;
        var vSph0Cnt = 0;
        var initVelMean = Vector3.Zero;
        var initVelVar = Vector3.Zero;

        foreach (var s in samples)
        {
            var b = BinOf(s.Age);
            var sp2 = s.Vel.LengthSquared();
            spdSqSum += sp2;
            spreadSqSum += (s.Vel - vel[b]).LengthSquared();
            var rVec = new Vector2(s.Pos.X, s.Pos.Y) - center2;
            var r = rVec.Length();
            if (r > 1f)
            {
                var rHat = rVec / r;
                var tHat = new Vector2(-rHat.Y, rHat.X);
                var vt = Vector2.Dot(new Vector2(s.Vel.X, s.Vel.Y), tHat);
                vTanAllSum += vt;
                vTanAllSq += vt * vt;
                vTanAllCnt++;
            }
        }
        foreach (var s in young)
        {
            initVelMean += s.Vel;
            var rVec = new Vector2(s.Pos.X, s.Pos.Y) - center2;
            if (rVec.Length() > 1f)
            {
                var vr = Vector2.Dot(new Vector2(s.Vel.X, s.Vel.Y), Vector2.Normalize(rVec));
                vRad0Sum += vr; vRad0Sq += vr * vr; vRad0Cnt++;
            }
            var dVec = s.Pos - spawnCenter3;
            if (dVec.Length() > 1f)
            {
                var vs = Vector3.Dot(s.Vel, Vector3.Normalize(dVec));
                vSph0Sum += vs; vSph0Sq += vs * vs; vSph0Cnt++;
            }
        }
        initVelMean /= young.Count;
        foreach (var s in young)
            initVelVar += (s.Vel - initVelMean) * (s.Vel - initVelMean);
        var initVelSpread = Vector3.SquareRoot(initVelVar / young.Count) * 1.7320508f;

        var speedRms = MathF.Sqrt((float) (spdSqSum / samples.Count));
        var speedSpread = MathF.Sqrt((float) (spreadSqSum / samples.Count));
        var bulkSpeed = vel.Average(v => v.Length());
        var avgVTan = vTanAllCnt > 0 ? (float) (vTanAllSum / vTanAllCnt) : 0f;
        var rmsVTan = vTanAllCnt > 0 ? MathF.Sqrt((float) (vTanAllSq / vTanAllCnt)) : 0f;
        var vRad0Mean = vRad0Cnt > 0 ? (float) (vRad0Sum / vRad0Cnt) : meanVRad[0];
        var vRad0Rms = vRad0Cnt > 0 ? MathF.Sqrt((float) (vRad0Sq / vRad0Cnt)) : MathF.Abs(meanVRad[0]);
        var vSph0Mean = vSph0Cnt > 0 ? (float) (vSph0Sum / vSph0Cnt) : meanVSph[0];
        var vSph0Rms = vSph0Cnt > 0 ? MathF.Sqrt((float) (vSph0Sq / vSph0Cnt)) : MathF.Abs(meanVSph[0]);

        // Also compute tracked displacement span so static particles don't trigger fake motion.
        var pMin = samples[0].Pos;
        var pMax = samples[0].Pos;
        foreach (var s in samples) { pMin = Vector3.Min(pMin, s.Pos); pMax = Vector3.Max(pMax, s.Pos); }

        // Angular speed per bin (rad/s), mesh angular velocity (deg/s), sprite rotation rate (deg/s), and (v, a) for force fitting.
        var angularByBin = new List<float>[Bins];
        for (var b = 0; b < Bins; b++) angularByBin[b] = [];
        var meshOmegaDeg = new List<Vector3>();
        var sprRotRates = new List<float>();
        var accelSamples = new List<(Vector3 Vel, Vector3 Acc)>();

        foreach (var pair in pairs)
        {
            var va = useVelAttr && IsValidVec3(pair.Prev.Velocity) ? pair.Prev.Velocity : pair.TrackedVel;
            var vb = useVelAttr && IsValidVec3(pair.Cur.Velocity) ? pair.Cur.Velocity : pair.TrackedVel;
            var ra = new Vector2(pair.Prev.Position.X + positionOffset.X, pair.Prev.Position.Y + positionOffset.Y) - center2;
            var rb = new Vector2(pair.Cur.Position.X + positionOffset.X, pair.Cur.Position.Y + positionOffset.Y) - center2;
            if (ra.Length() > 2f && rb.Length() > 2f)
            {
                var dTheta = MathF.Atan2(ra.X * rb.Y - ra.Y * rb.X, Vector2.Dot(ra, rb));
                angularByBin[BinOf(pair.Cur.NormalizedAge)].Add(dTheta / pair.Dt);
            }

            if (useVelAttr && IsValidVec3(va) && IsValidVec3(vb))
            {
                var acc = (vb - va) / pair.Dt;
                if (IsValidVec3(acc) && acc.Length() < 1e5f)
                    accelSamples.Add((va, acc));
            }

            if (isMesh && IsValidQuat(pair.Prev.MeshOrientation) && IsValidQuat(pair.Cur.MeshOrientation))
            {
                // Body-frame delta: Prev * dq = Cur, matching UE 5 UpdateMeshOrientation's MultiplyQuaternion(MeshOrientation, dq).
                var dq = Quaternion.Normalize(Quaternion.Inverse(Quaternion.Normalize(pair.Prev.MeshOrientation)) * Quaternion.Normalize(pair.Cur.MeshOrientation));
                if (dq.W < 0f) dq = new Quaternion(-dq.X, -dq.Y, -dq.Z, -dq.W);
                var sinHalf = MathF.Sqrt(dq.X * dq.X + dq.Y * dq.Y + dq.Z * dq.Z);
                if (sinHalf > 1e-5f)
                {
                    var angRad = 2f * MathF.Atan2(sinHalf, dq.W);
                    var axis = new Vector3(dq.X, dq.Y, dq.Z) / sinHalf;
                    var degPerSec = axis * (angRad / pair.Dt * 57.2957795f);
                    if (degPerSec.Length() < 3600f)
                        meshOmegaDeg.Add(degPerSec);
                }
            }
            else if (!isMesh && float.IsFinite(pair.Prev.SpriteRotation) && float.IsFinite(pair.Cur.SpriteRotation))
            {
                var dRot = pair.Cur.SpriteRotation - pair.Prev.SpriteRotation;
                while (dRot > 180f) dRot -= 360f;
                while (dRot < -180f) dRot += 360f;
                var rate = dRot / pair.Dt;
                if (MathF.Abs(rate) < 3600f)
                    sprRotRates.Add(rate);
            }
        }

        // Fit linear drag (a_xy ≈ -drag * v_xy) and gravity (a_z + drag * v_z ≈ g_z) and residual curl/noise.
        float drag = 0f, gravityZ = 0f, noiseStrength = 0f;
        if (accelSamples.Count >= 12)
        {
            double vxySq = 0, negVdotA = 0;
            foreach (var (v, a) in accelSamples)
            {
                vxySq += v.X * v.X + v.Y * v.Y;
                negVdotA += -(v.X * a.X + v.Y * a.Y);
            }
            if (vxySq > 1e3)
            {
                var dFit = (float) (negVdotA / vxySq);
                if (dFit is > 0.08f and < 20f)
                    drag = dFit;
            }
            var gzList = accelSamples.Select(x => x.Acc.Z + drag * x.Vel.Z).ToList();
            gzList.Sort();
            var gzMed = gzList[gzList.Count / 2];
            var gzIqr = gzList[gzList.Count * 3 / 4] - gzList[gzList.Count / 4];
            if (MathF.Abs(gzMed) > 25f && gzIqr < MathF.Max(200f, MathF.Abs(gzMed) * 1.5f))
                gravityZ = Math.Clamp(gzMed, -5000f, 5000f);

            double resSq = 0;
            foreach (var (v, a) in accelSamples)
            {
                var res = a - new Vector3(0f, 0f, gravityZ) + drag * v;
                resSq += res.LengthSquared();
            }
            var resRms = MathF.Sqrt((float) (resSq / accelSamples.Count));
            if (resRms > 30f && resRms < 5000f)
                noiseStrength = resRms;
        }

        // Tracked angular speed around Z axis
        var omega = new float[Bins];
        var omegaCnt = new int[Bins];
        for (var b = 0; b < Bins; b++)
        {
            var list = angularByBin[b];
            if (list.Count < 3) continue;
            list.Sort();
            omega[b] = list[list.Count / 2];
            omegaCnt[b] = 1;
        }
        FillGaps(omegaCnt, omega);
        var angle = new float[Bins];
        for (var b = 1; b < Bins; b++)
            angle[b] = angle[b - 1] + 0.5f * (omega[b] + omega[b - 1]) * life / (Bins - 1);
        var orbitRadPerSec = life > 0f ? angle[Bins - 1] / life : 0f;

        // Tracked mesh angular velocity (body-frame deg/s): avoid mixing unrelated random axes via per-axis median.
        var angVelDeg = Vector3.Zero;
        if (meshOmegaDeg.Count >= 4)
        {
            var meanAxis = Vector3.Zero;
            var speeds = new List<float>(meshOmegaDeg.Count);
            foreach (var w in meshOmegaDeg)
            {
                var sp = w.Length();
                speeds.Add(sp);
                if (sp > 1e-3f) meanAxis += w / sp;
            }
            speeds.Sort();
            var medSpd = speeds[speeds.Count / 2];
            var coherence = meanAxis.Length() / meshOmegaDeg.Count;
            if (medSpd > 1f && coherence >= 0.65f && meanAxis.LengthSquared() > 1e-6f)
            {
                angVelDeg = Vector3.Normalize(meanAxis) * medSpd;
            }
            else if (medSpd > 1f)
            {
                // Incoherent tumbling across particles: use gentle speed along dominant median axis direction instead of inflated diagonal.
                var xs = meshOmegaDeg.Select(x => x.X).OrderBy(x => x).ToArray();
                var ys = meshOmegaDeg.Select(x => x.Y).OrderBy(x => x).ToArray();
                var zs = meshOmegaDeg.Select(x => x.Z).OrderBy(x => x).ToArray();
                var medVec = new Vector3(xs[xs.Length / 2], ys[ys.Length / 2], zs[zs.Length / 2]);
                if (medVec.LengthSquared() > 1e-3f)
                    angVelDeg = Vector3.Normalize(medVec) * medSpd;
            }
        }
        var sprRotRateDeg = 0f;
        if (sprRotRates.Count >= 4)
        {
            sprRotRates.Sort();
            sprRotRateDeg = sprRotRates[sprRotRates.Count / 2];
        }

        // Burst vs steady spawn detection
        var isBurst = false;
        var burstCount = 0;
        var loopDuration = MathF.Max(life, 0.5f);
        if (spawnEvents.Count >= 1)
        {
            var counts = spawnEvents.Select(e => e.Count).OrderBy(c => c).ToArray();
            var peak = counts[^1];
            var med = counts[counts.Length / 2];
            var avgLive = liveSum / (float) liveFrames;
            if (peak >= 4 && (spawnEvents.Count <= 3 || peak >= med * 3f) && peak >= avgLive * 0.4f)
            {
                isBurst = true;
                burstCount = Math.Max(1, peak);
                if (spawnEvents.Count >= 2)
                {
                    var bigEvents = spawnEvents.Where(e => e.Count >= peak * 0.5f).ToList();
                    if (bigEvents.Count >= 2)
                    {
                        var gap = (bigEvents[^1].Time - bigEvents[0].Time) / (bigEvents.Count - 1);
                        if (gap is >= 0.1f and <= 60f)
                            loopDuration = gap;
                    }
                }
            }
        }

        float avgR = 0f, avgStdR = 0f;
        for (var b = 0; b < Bins; b++) { avgR += meanR[b]; avgStdR += stdR[b]; }
        avgR /= Bins; avgStdR /= Bins;

        // Classify MotionMode cleanly!
        var trackedDispMax = pairs.Count > 0 ? pairs.Max(pr => Vector3.Distance(pr.Prev.Position, pr.Cur.Position)) : 0f;
        var isStatic = speedRms < 5f && trackedDispMax < 0.5f;
        // Require coherent tangential speed so particles drifting near the origin aren't misclassified as Vortex.
        var isVortex = !isStatic && avgR > 2f && MathF.Abs(orbitRadPerSec) > 0.15f &&
                       MathF.Abs(angle[Bins - 1]) > 0.4f && MathF.Abs(avgVTan) > MathF.Max(15f, rmsVTan * 0.35f);
        var isSphRadial = !isStatic && !isVortex && MathF.Abs(vSph0Mean) > 20f && MathF.Abs(vSph0Mean) / MathF.Max(1f, vSph0Rms) > 0.45f;
        var isXyRadial = !isStatic && !isVortex && !isSphRadial && MathF.Abs(vRad0Mean) > 20f && MathF.Abs(vRad0Mean) / MathF.Max(1f, vRad0Rms) > 0.45f;
        var isRadial = isSphRadial || isXyRadial;
        var isBulkPath = !isStatic && !isVortex && !isRadial && bulkSpeed > 5f && speedSpread / MathF.Max(1f, bulkSpeed) < 0.45f;

        var motionMode = isStatic ? "Static"
            : isVortex ? "Vortex"
            : isRadial ? "Radial"
            : isBulkPath ? "BulkPath"
            : "Ballistic";
        var radialMode = isSphRadial ? "Sphere" : (isXyRadial || (isVortex && MathF.Abs(vRad0Mean) > 15f) ? "XY" : "None");
        var isRing = avgR > 5f && avgStdR / avgR < 0.35f;

        var avgLiveCount = liveSum / (float) liveFrames;
        var baked = new BakedMotion
        {
            Model = (isVortex || isRing) ? "Cylindrical" : "Displacement",
            MotionMode = motionMode,
            RadialMode = radialMode,
            Lifetime = life,
            MaxParticles = Math.Max(1, (int) MathF.Ceiling(avgLiveCount * 1.25f)),
            SpawnRate = MathF.Max(0.01f, avgLiveCount / life),
            IsBurst = isBurst,
            BurstCount = burstCount,
            LoopDuration = loopDuration,
            SampleCount = samples.Count,
            Center = [center2.X, center2.Y, spawnCenter3.Z],
            OrbitRadPerSec = orbitRadPerSec,
            TangentialSpeed = avgVTan,
            RadialSpeed = isSphRadial ? vSph0Mean : vRad0Mean,
            SpeedRms = speedRms,
            SpeedSpread = speedSpread,
            InitialVelMean = [initVelMean.X, initVelMean.Y, initVelMean.Z],
            InitialVelSpread = [initVelSpread.X, initVelSpread.Y, initVelSpread.Z],
            Drag = drag,
            GravityZ = gravityZ,
            NoiseStrength = noiseStrength,
            AngularVelocityDeg = [angVelDeg.X, angVelDeg.Y, angVelDeg.Z],
            SpriteRotationRateDeg = sprRotRateDeg,
            MeanPosition = pos.Select(p => new[] { p.X, p.Y, p.Z }).ToArray(),
            MeanRadius = meanR,
            Angle = angle,
            InitialColor = [color[0].X, color[0].Y, color[0].Z, color[0].W],
            InitialSize = isMesh ? [scale[0].X, scale[0].Y, scale[0].Z] : [size[0].X, size[0].Y, 1f],
            UsedRealVelocity = useVelAttr,
            UidMatchCount = uidMatches,
        };

        // Size randomness relative to the mean of the youngest bin
        if (young.Count >= 4)
        {
            var vals = young.Select(s => isMesh ? s.Scale.X : s.Size.X).ToArray();
            var mean = vals.Average();
            if (mean > 1e-4f)
            {
                var std = MathF.Sqrt(vals.Select(v => (v - mean) * (v - mean)).Average());
                baked.SizeJitter = Math.Clamp(std / mean * 1.7320508f, 0f, 0.95f);
            }
        }

        // Spawn distribution from the youngest particles
        var yv = Vector3.Zero;
        foreach (var s in young) yv += (s.Pos - youngPosMean) * (s.Pos - youngPosMean);
        var ysd = Vector3.SquareRoot(yv / young.Count);
        var yr = young.Select(s => (new Vector2(s.Pos.X, s.Pos.Y) - center2).Length()).ToArray();
        var yrMean = yr.Average();
        var yrStd = MathF.Sqrt(yr.Select(r => (r - yrMean) * (r - yrMean)).Average());
        if (yrMean > 5f && yrStd / yrMean < 0.35f)
        {
            baked.SpawnShape = "Cylinder";
            baked.SpawnCenter = [center2.X, center2.Y, youngPosMean.Z];
            baked.SpawnRadius = yrMean + yrStd * 1.7320508f;
            baked.SpawnInnerRadius = MathF.Max(0f, yrMean - yrStd * 1.7320508f);
            baked.SpawnHeight = ysd.Z * 2f * 1.7320508f;
        }
        else
        {
            baked.SpawnShape = "Box";
            baked.SpawnCenter = [youngPosMean.X, youngPosMean.Y, youngPosMean.Z];
            var box = ysd * 2f * 1.7320508f;
            baked.SpawnSize = [box.X, box.Y, box.Z];
        }

        // Keys (real velocity per bin — zero finite-difference spikes!)
        var keyStep = 1f / (Bins - 1);
        baked.VelocityKeys = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, vel[b2].X, vel[b2].Y, vel[b2].Z }).ToArray();
        baked.RadialSpeedKeys = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, isSphRadial ? meanVSph[b2] : meanVRad[b2] }).ToArray();
        baked.ColorKeys = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, color[b2].X, color[b2].Y, color[b2].Z, color[b2].W }).ToArray();
        baked.DynParamKeys = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, dyn[b2].X, dyn[b2].Y, dyn[b2].Z, dyn[b2].W }).ToArray();

        if (isMesh)
        {
            var maxS = new Vector3(
                scale.Max(v => MathF.Abs(v.X)),
                scale.Max(v => MathF.Abs(v.Y)),
                scale.Max(v => MathF.Abs(v.Z)));
            static float Ref(float m, float fallback) => m > 1e-5f ? m : (MathF.Abs(fallback) > 1e-5f ? fallback : 1f);
            var rx = Ref(maxS.X, scale[0].X);
            var ry = Ref(maxS.Y, scale[0].Y);
            var rz = Ref(maxS.Z, scale[0].Z);
            baked.InitialSize = [rx, ry, rz];
            baked.ScaleKeys = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, scale[b2].X / rx, scale[b2].Y / ry, scale[b2].Z / rz }).ToArray();
        }
        else
        {
            var maxX = size.Max(v => MathF.Abs(v.X));
            var maxY = size.Max(v => MathF.Abs(v.Y));
            var rx = maxX > 1e-4f ? maxX : (MathF.Abs(size[0].X) > 1e-4f ? size[0].X : 1f);
            var ry = maxY > 1e-4f ? maxY : rx;
            baked.InitialSize = [rx, ry, 1f];
            baked.SizeKeys = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, size[b2].X / rx }).ToArray();
            baked.SizeKeysXY = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, size[b2].X / rx, size[b2].Y / ry }).ToArray();
        }

        if (isMesh)
        {
            var q0 = samples[0].Rot;
            var constant = samples.All(s => MathF.Abs(Quaternion.Dot(s.Rot, q0)) > 0.995f);
            if (constant && !q0.IsIdentity)
                baked.Orientation = [q0.X, q0.Y, q0.Z, q0.W];
        }

        return baked;
    }

    private static bool IsValidVec3(Vector3 v) => float.IsFinite(v.X + v.Y + v.Z) && v.LengthSquared() < 1e14f;
    private static bool IsValidVec4(Vector4 v) => float.IsFinite(v.X + v.Y + v.Z + v.W);
    private static bool IsValidQuat(Quaternion q) => float.IsFinite(q.X + q.Y + q.Z + q.W) && q.LengthSquared() > 1e-6f;
    private static int BinOf(float normalizedAge) => Math.Clamp((int) MathF.Round(Math.Clamp(normalizedAge, 0f, 1f) * (Bins - 1)), 0, Bins - 1);

    private static void FillGaps<T>(int[] counts, T[] values)
    {
        var first = Array.FindIndex(counts, c => c > 0);
        if (first < 0) return;
        for (var b = 0; b < first; b++) values[b] = values[first];
        for (var b = first + 1; b < values.Length; b++)
            if (counts[b] == 0) values[b] = values[b - 1];
    }
}
