using System.Globalization;
using System.Numerics;
using System.Text;
using UExplorer.Scene;

namespace UExplorer.Export;

/// <summary>
/// Bakes what UExplorer's own Niagara renderer shows (the cooked VectorVM simulation) into a compact per-age motion description
/// that the UE 5 importer can reproduce exactly with Niagara custom expressions, instead of guessing spawn shapes and forces.
///
/// The cooked simulation is run on a private clone (so the editor viewport is not disturbed), warmed up into steady state and
/// sampled every 1/30 s. Particles are binned by Particles.NormalizedAge; per bin we keep the mean position, scale / sprite size,
/// color and dynamic material parameter, plus how the position is distributed around the emitter axis. Two motion models:
///  - Displacement: Position = SpawnPosition + D(age). Spawn positions are a box fitted to the youngest particles.
///    (rising rings, smoke drift, anything that does not orbit)
///  - Cylindrical: Position = Center + (cos T, sin T) * R(age) + Z(age), T = random start angle + integrated angular speed.
///    (vortex bubbles, orbiting fish, hollow rings)
/// Per-particle randomness is reproduced with a hash of Particles.UniqueID (uniform, same spread as the cooked distribution).
/// </summary>
public static class NiagaraMotionBaker
{
    public const int Bins = 16;
    private const float SampleDt = 1f / 60f;

    public sealed class BakedMotion
    {
        public string Model { get; set; } = "Displacement";
        public float Lifetime { get; set; }
        public float SpawnRate { get; set; }
        public int MaxParticles { get; set; }
        public int SampleCount { get; set; }
        public float[] Center { get; set; } = new float[3];
        public float SizeJitter { get; set; }
        public float[]? Orientation { get; set; }
        public float[] InitialColor { get; set; } = [1, 1, 1, 1];
        public float[] InitialSize { get; set; } = [1, 1, 1];
        /// <summary>Average orbit speed around the emitter Z axis (rad/s). Diagnostic; orbiting is not reproduced yet.</summary>
        public float OrbitRadPerSec { get; set; }

        /// <summary>Spawn distribution of the youngest particles: "Box" (Center, Size) or "Cylinder" (Center, Radius, InnerRadius, Height).</summary>
        public string SpawnShape { get; set; } = "Box";
        public float[] SpawnCenter { get; set; } = new float[3];
        public float[] SpawnSize { get; set; } = new float[3];
        public float SpawnRadius { get; set; }
        public float SpawnInnerRadius { get; set; }
        public float SpawnHeight { get; set; }

        /// <summary>[NormalizedAge, X, Y, Z] velocity in cm/s (simulation space). Integrating it over the lifetime reproduces the
        /// cooked mean path D(age) exactly at the 16 keys.</summary>
        public float[][] VelocityKeys { get; set; } = [];
        /// <summary>[NormalizedAge, X, Y, Z] mesh scale relative to InitialSize.</summary>
        public float[][] ScaleKeys { get; set; } = [];
        /// <summary>[NormalizedAge, factor] sprite size relative to InitialSize.</summary>
        public float[][] SizeKeys { get; set; } = [];
        /// <summary>[NormalizedAge, R, G, B, A].</summary>
        public float[][] ColorKeys { get; set; } = [];

        // Diagnostics
        public float[][] MeanPosition { get; set; } = [];
        public float[] MeanRadius { get; set; } = [];
        public float[] Angle { get; set; } = [];
    }

    private readonly record struct Sample(float Age, Vector3 Pos, Vector3 Scale, Vector2 Size, Vector4 Color, Vector4 Dyn, Quaternion Rot);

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

        var samples = new List<Sample>(4096);
        var frames = new List<NiagaraSimulatedParticle[]>();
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
                foreach (var p in copy)
                {
                    if (!float.IsFinite(p.Position.X + p.Position.Y + p.Position.Z) || p.Position.Length() > 1e7f)
                        continue;
                    var spriteSz = new Vector2(p.SpriteSize.X, p.SpriteSize.Y) * sizeMultiplier;
                    samples.Add(new Sample(Math.Clamp(p.NormalizedAge, 0f, 1f), p.Position + positionOffset, p.Scale, spriteSz, p.Color,
                        p.DynamicMaterialParameter, p.MeshOrientation));
                }
            }
        }
        catch
        {
            return null;
        }

        if (samples.Count < 8 || liveFrames == 0)
            return null;

        // Real particle lifetime and velocities: match each particle to its nearest older self one recorded frame earlier.
        var frameDt = 2f * SampleDt;
        var ageRates = new List<float>();
        var angularByBin = new List<float>[Bins];
        for (var b = 0; b < Bins; b++) angularByBin[b] = [];

        var center2 = Vector2.Zero;
        foreach (var s in samples) center2 += new Vector2(s.Pos.X, s.Pos.Y);
        center2 /= samples.Count;

        for (var f = 1; f < frames.Count && f < 90; f++)
        {
            var prev = frames[f - 1];
            var cur = frames[f];
            foreach (var pb in cur)
            {
                if (pb.NormalizedAge < 0.02f)
                    continue;
                var best = -1;
                var bestD = float.MaxValue;
                for (var i = 0; i < prev.Length; i++)
                {
                    var pa = prev[i];
                    var da = pb.NormalizedAge - pa.NormalizedAge;
                    if (da <= 0f || da > 0.5f)
                        continue;
                    var d = Vector3.DistanceSquared(pa.Position, pb.Position) + da * da * 1e4f;
                    if (d < bestD) { bestD = d; best = i; }
                }
                if (best < 0)
                    continue;
                var a = prev[best];
                ageRates.Add((pb.NormalizedAge - a.NormalizedAge) / frameDt);

                var ra = new Vector2(a.Position.X, a.Position.Y) - center2;
                var rb = new Vector2(pb.Position.X, pb.Position.Y) - center2;
                if (ra.Length() > 2f && rb.Length() > 2f)
                {
                    var dTheta = MathF.Atan2(ra.X * rb.Y - ra.Y * rb.X, Vector2.Dot(ra, rb));
                    angularByBin[BinOf(pb.NormalizedAge)].Add(dTheta / frameDt);
                }
            }
        }

        if (ageRates.Count >= 8)
        {
            ageRates.Sort();
            var rate = ageRates[ageRates.Count / 2];
            if (rate > 1e-3f)
                life = Math.Clamp(1f / rate, 0.05f, 120f);
        }

        // Per-age statistics
        var cnt = new int[Bins];
        var pos = new Vector3[Bins];
        var scale = new Vector3[Bins];
        var size = new Vector2[Bins];
        var color = new Vector4[Bins];
        var dyn = new Vector4[Bins];
        var rSum = new float[Bins];
        var rSq = new float[Bins];
        var zSq = new float[Bins];
        foreach (var s in samples)
        {
            var b = BinOf(s.Age);
            cnt[b]++;
            pos[b] += s.Pos;
            scale[b] += s.Scale;
            size[b] += s.Size;
            color[b] += s.Color;
            dyn[b] += s.Dyn;
            var r = (new Vector2(s.Pos.X, s.Pos.Y) - center2).Length();
            rSum[b] += r;
            rSq[b] += r * r;
            zSq[b] += s.Pos.Z * s.Pos.Z;
        }

        var meanR = new float[Bins];
        var stdR = new float[Bins];
        var stdZ = new float[Bins];
        for (var b = 0; b < Bins; b++)
        {
            if (cnt[b] == 0) continue;
            var inv = 1f / cnt[b];
            pos[b] *= inv; scale[b] *= inv; size[b] *= inv; color[b] *= inv; dyn[b] *= inv;
            meanR[b] = rSum[b] * inv;
            stdR[b] = MathF.Sqrt(MathF.Max(0f, rSq[b] * inv - meanR[b] * meanR[b]));
            stdZ[b] = MathF.Sqrt(MathF.Max(0f, zSq[b] * inv - pos[b].Z * pos[b].Z));
        }
        FillGaps(cnt, pos); FillGaps(cnt, scale); FillGaps(cnt, size); FillGaps(cnt, color); FillGaps(cnt, dyn);
        FillGaps(cnt, meanR); FillGaps(cnt, stdR); FillGaps(cnt, stdZ);

        // Angular speed per bin (rad/s) -> cumulative angle over normalized age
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

        float avgR = 0f, avgStdR = 0f;
        for (var b = 0; b < Bins; b++) { avgR += meanR[b]; avgStdR += stdR[b]; }
        avgR /= Bins; avgStdR /= Bins;
        var isRing = avgR > 5f && avgStdR / avgR < 0.35f;
        var orbits = MathF.Abs(angle[Bins - 1]) > 0.6f && avgR > 5f;
        var cylindrical = isRing || orbits;

        var baked = new BakedMotion
        {
            Lifetime = life,
            MaxParticles = Math.Max(1, (int) MathF.Ceiling(liveSum / (float) liveFrames * 1.25f)),
            SpawnRate = MathF.Max(0.01f, liveSum / (float) liveFrames / life),
            SampleCount = samples.Count,
            Center = [center2.X, center2.Y, 0f],
            MeanPosition = pos.Select(p => new[] { p.X, p.Y, p.Z }).ToArray(),
            MeanRadius = meanR,
            Angle = angle,
            InitialColor = [color[0].X, color[0].Y, color[0].Z, color[0].W],
            InitialSize = isMesh ? [scale[0].X, scale[0].Y, scale[0].Z] : [size[0].X, size[0].Y, 1f]
        };

        // Size randomness relative to the mean of the youngest bin
        {
            var youngest = samples.Where(s => s.Age < 1f / Bins).ToList();
            if (youngest.Count >= 4)
            {
                var vals = youngest.Select(s => isMesh ? s.Scale.X : s.Size.X).ToArray();
                var mean = vals.Average();
                if (mean > 1e-4f)
                {
                    var std = MathF.Sqrt(vals.Select(v => (v - mean) * (v - mean)).Average());
                    baked.SizeJitter = Math.Clamp(std / mean * 1.7320508f, 0f, 0.95f);
                }
            }
        }

        baked.Model = cylindrical ? "Cylindrical" : "Displacement";
        baked.OrbitRadPerSec = life > 0f ? angle[Bins - 1] / life : 0f;

        // Spawn distribution from the youngest bin
        var young = samples.Where(sm => BinOf(sm.Age) == 0).Select(sm => sm.Pos).ToList();
        if (young.Count < 2) young = samples.Select(sm => sm.Pos).ToList();
        var ym = Vector3.Zero;
        foreach (var p in young) ym += p;
        ym /= young.Count;
        var yv = Vector3.Zero;
        foreach (var p in young) yv += (p - ym) * (p - ym);
        var ysd = Vector3.SquareRoot(yv / young.Count);
        var yr = young.Select(p => (new Vector2(p.X, p.Y) - center2).Length()).ToArray();
        var yrMean = yr.Average();
        var yrStd = MathF.Sqrt(yr.Select(r => (r - yrMean) * (r - yrMean)).Average());
        if (yrMean > 5f && yrStd / yrMean < 0.35f)
        {
            baked.SpawnShape = "Cylinder";
            baked.SpawnCenter = [center2.X, center2.Y, ym.Z];
            baked.SpawnRadius = yrMean + yrStd * 1.7320508f;
            baked.SpawnInnerRadius = MathF.Max(0f, yrMean - yrStd * 1.7320508f);
            baked.SpawnHeight = ysd.Z * 2f * 1.7320508f;
        }
        else
        {
            baked.SpawnShape = "Box";
            baked.SpawnCenter = [ym.X, ym.Y, ym.Z];
            var box = ysd * 2f * 1.7320508f;
            baked.SpawnSize = [box.X, box.Y, box.Z];
        }

        // Velocity keys: central differences of the mean path over normalized age, converted to cm/s
        var keyStep = 1f / (Bins - 1);
        var vel = new Vector3[Bins];
        for (var b2 = 0; b2 < Bins; b2++)
        {
            var lo = Math.Max(0, b2 - 1);
            var hi = Math.Min(Bins - 1, b2 + 1);
            vel[b2] = (pos[hi] - pos[lo]) / ((hi - lo) * keyStep) / life;
        }
        baked.VelocityKeys = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, vel[b2].X, vel[b2].Y, vel[b2].Z }).ToArray();
        baked.ColorKeys = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, color[b2].X, color[b2].Y, color[b2].Z, color[b2].W }).ToArray();
        if (isMesh)
        {
            var s0 = scale[0];
            float Rel(float v, float v0) => MathF.Abs(v0) > 1e-5f ? v / v0 : 1f;
            baked.ScaleKeys = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, Rel(scale[b2].X, s0.X), Rel(scale[b2].Y, s0.Y), Rel(scale[b2].Z, s0.Z) }).ToArray();
        }
        else
        {
            var z0 = size[0].X;
            baked.SizeKeys = Enumerable.Range(0, Bins).Select(b2 => new[] { b2 * keyStep, MathF.Abs(z0) > 1e-4f ? size[b2].X / z0 : 1f }).ToArray();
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

    private static int BinOf(float normalizedAge) => Math.Clamp((int) MathF.Round(Math.Clamp(normalizedAge, 0f, 1f) * (Bins - 1)), 0, Bins - 1);

    private static void FillGaps<T>(int[] counts, T[] values)
    {
        var first = Array.FindIndex(counts, c => c > 0);
        if (first < 0) return;
        for (var b = 0; b < first; b++) values[b] = values[first];
        for (var b = first + 1; b < values.Length; b++)
            if (counts[b] == 0) values[b] = values[b - 1];
    }

    private static string F(float v)
    {
        if (!float.IsFinite(v)) v = 0f;
        var s = v.ToString("0.0#####", CultureInfo.InvariantCulture);
        return s == "-0.0" ? "0.0" : s;
    }

    // Piecewise linear curve over normalized age with uniform keys: v0 + sum_i (v_i - v_{i-1}) * saturate(a*(N-1) - (i-1))
    private static string Segment(int i, string a) => $"saturate({a} * {F(Bins - 1)} - {F(i - 1)})";

    private static string Curve1(float[] v, string a)
    {
        var sb = new StringBuilder($"({F(v[0])}");
        for (var i = 1; i < v.Length; i++)
        {
            var d = v[i] - v[i - 1];
            if (MathF.Abs(d) < 1e-5f) continue;
            sb.Append($" + {F(d)} * {Segment(i, a)}");
        }
        return sb.Append(')').ToString();
    }

    private static string Curve2(Vector2[] v, string a)
    {
        var sb = new StringBuilder($"(float2({F(v[0].X)}, {F(v[0].Y)})");
        for (var i = 1; i < v.Length; i++)
        {
            var d = v[i] - v[i - 1];
            if (d.LengthSquared() < 1e-10f) continue;
            sb.Append($" + float2({F(d.X)}, {F(d.Y)}) * {Segment(i, a)}");
        }
        return sb.Append(')').ToString();
    }

    private static string Curve3(Vector3[] v, string a)
    {
        var sb = new StringBuilder($"(float3({F(v[0].X)}, {F(v[0].Y)}, {F(v[0].Z)})");
        for (var i = 1; i < v.Length; i++)
        {
            var d = v[i] - v[i - 1];
            if (d.LengthSquared() < 1e-10f) continue;
            sb.Append($" + float3({F(d.X)}, {F(d.Y)}, {F(d.Z)}) * {Segment(i, a)}");
        }
        return sb.Append(')').ToString();
    }

    private static string Curve4(Vector4[] v, string a)
    {
        var sb = new StringBuilder($"(float4({F(v[0].X)}, {F(v[0].Y)}, {F(v[0].Z)}, {F(v[0].W)})");
        for (var i = 1; i < v.Length; i++)
        {
            var d = v[i] - v[i - 1];
            if (d.LengthSquared() < 1e-10f) continue;
            sb.Append($" + float4({F(d.X)}, {F(d.Y)}, {F(d.Z)}, {F(d.W)}) * {Segment(i, a)}");
        }
        return sb.Append(')').ToString();
    }
}
