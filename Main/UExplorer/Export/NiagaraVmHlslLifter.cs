using System.Globalization;
using System.Numerics;
using System.Text;
using UExplorer.Rendering;
using UExplorer.Scene;

namespace UExplorer.Export;

/// <summary>
/// Lifts cooked UE 4.27 (17.50) Niagara VectorVM bytecode into literal HLSL suitable for UE 5.9 UNiagaraNodeCustomHlsl.
/// Returns null when a script uses unsupported external data interfaces (e.g., AttributeReader, SkeletalMesh) so callers
/// can fall back cleanly to NiagaraMotionBaker.
/// </summary>
public static class NiagaraVmHlslLifter
{
    public sealed class LiftedPin
    {
        public string Name { get; set; } = "";
        public string NiagaraType { get; set; } = "float"; // float | int
        public string AttributeName { get; set; } = "";    // e.g. "Position.x", "Velocity.z", "UniqueID"
        public string SlotKey { get; set; } = "";          // e.g. "f0", "i2"
    }

    public sealed class LiftedUserInput
    {
        public string Name { get; set; } = "";        // e.g. "User.BadnessColor"
        public string PinName { get; set; } = "";     // e.g. "VM_User_BadnessColor"
        public string NiagaraType { get; set; } = ""; // Float | Int | Bool | Vector2 | Vector3 | Position | Vector4 | LinearColor | Quat
    }

    public sealed class LiftedScript
    {
        public string Stage { get; set; } = ""; // Spawn | Update
        public string Hlsl { get; set; } = "";
        public List<LiftedPin> Inputs { get; set; } = [];
        public List<LiftedPin> Outputs { get; set; } = [];
        public List<LiftedUserInput> UserInputs { get; set; } = [];
        public List<string> ExternalFuncs { get; set; } = [];
        public int InstructionCount { get; set; }
    }

    public sealed class LiftedEmitterVm
    {
        public LiftedScript? Spawn { get; set; }
        public LiftedScript? Update { get; set; }
        public string SkipReason { get; set; } = "";
    }

    public static LiftedEmitterVm TryLiftEmitter(NiagaraEmitterVmSimulation? sim, int meshVariantCount = 1)
    {
        var result = new LiftedEmitterVm();
        if (sim is null || !sim.HasVmPrograms)
        {
            result.SkipReason = "no_vm";
            return result;
        }
        if (sim.SpawnProgram is { IsValid: true } sp)
        {
            result.Spawn = TryLiftScript(sp, sim.DataSetLayout, "Spawn", meshVariantCount, out var err);
            if (result.Spawn is null) { result.SkipReason = "spawn:" + err; return result; }
        }
        if (sim.UpdateProgram is { IsValid: true } up)
        {
            result.Update = TryLiftScript(up, sim.DataSetLayout, "Update", meshVariantCount, out var err);
            if (result.Update is null) { result.SkipReason = "update:" + err; return result; }
        }
        return result;
    }

    public static LiftedScript? TryLiftScript(
        NiagaraVmProgram program,
        NiagaraDataSetCompiledLayout? layout,
        string stage,
        int meshVariantCount,
        out string skipReason)
    {
        skipReason = "";
        if (!program.IsValid) { skipReason = "invalid"; return null; }

        NiagaraDataInterfaceRuntime? ResolveDi(string ownerName, int cursor)
        {
            if (!string.IsNullOrEmpty(ownerName) && program.DataInterfaceInfos.Length > 0)
            {
                for (int i = 0; i < program.DataInterfaceInfos.Length; i++)
                {
                    var info = program.DataInterfaceInfos[i];
                    if (info.Name.Equals(ownerName, StringComparison.OrdinalIgnoreCase))
                    {
                        var idx = info.UserPtrIdx >= 0 ? info.UserPtrIdx : i;
                        if (idx >= 0 && idx < program.DataInterfaces.Length && program.DataInterfaces[idx] is not null)
                            return program.DataInterfaces[idx];
                        if (i < program.DataInterfaces.Length && program.DataInterfaces[i] is not null)
                            return program.DataInterfaces[i];
                    }
                }
            }
            if (cursor >= 0 && program.DataInterfaces.Length > 0)
                return program.DataInterfaces[Math.Clamp(cursor % program.DataInterfaces.Length, 0, program.DataInterfaces.Length - 1)];
            return null;
        }

        static bool IsSupportedArrayDi(NiagaraDataInterfaceRuntime? di) =>
            di is not null && di.IsArrayDi && di.ArrayStride > 0;

        static bool IsArrayLengthFunc(string name) =>
            name.Equals("Length", StringComparison.OrdinalIgnoreCase) || name.EndsWith(".Length", StringComparison.OrdinalIgnoreCase);

        static bool IsArrayGetFunc(string name) =>
            name.Equals("Get", StringComparison.OrdinalIgnoreCase) || name.EndsWith(".Get", StringComparison.OrdinalIgnoreCase);

        // Check external functions up front
        foreach (var f in program.ExternalFunctions)
        {
            var n = f.Name ?? "";
            var o = f.OwnerName ?? "";
            var ok = n.Contains("SampleCurve", StringComparison.OrdinalIgnoreCase)
                || n.Contains("SampleFloatCurve", StringComparison.OrdinalIgnoreCase)
                || n.Contains("SampleVector2DCurve", StringComparison.OrdinalIgnoreCase)
                || n.Contains("SampleVectorCurve", StringComparison.OrdinalIgnoreCase)
                || n.Contains("SampleColorCurve", StringComparison.OrdinalIgnoreCase)
                || n.Contains("GetNumMeshes", StringComparison.OrdinalIgnoreCase)
                || n.Contains("FastPathDot4", StringComparison.OrdinalIgnoreCase)
                || n.Contains("TransformPosition", StringComparison.OrdinalIgnoreCase)
                || n.Contains("TransformVector", StringComparison.OrdinalIgnoreCase)
                || n.Contains("MatrixToQuaternion", StringComparison.OrdinalIgnoreCase)
                || n.Contains("SampleNoiseField", StringComparison.OrdinalIgnoreCase)
                || n.Contains("SampleCurlNoise", StringComparison.OrdinalIgnoreCase)
                || n.Contains("SampleField", StringComparison.OrdinalIgnoreCase)
                || ((IsArrayLengthFunc(n) || IsArrayGetFunc(n)) && IsSupportedArrayDi(ResolveDi(o, -1)));
            if (!ok)
            {
                skipReason = $"unsupported_ext:{o}.{n}";
                return null;
            }
        }

        // Build constant buffer template (UE4 17.50 layout: fixed randomSeed=1)
        var cb = NiagaraVmInterpreter.BuildConstantBuffer(
            program, 1f / 60f, 0f, 0f, 0f, 1, 0, 1, Matrix4x4.Identity, tickCount: 0);
        var cbWords = (cb.Length + 3) / 4;
        var cbUints = new uint[cbWords];
        Buffer.BlockCopy(cb, 0, cbUints, 0, cb.Length);

        var bc = program.ByteCode;

        var inFloatSlots = new SortedSet<int>();
        var inIntSlots = new SortedSet<int>();
        var outFloatSlots = new SortedSet<int>();
        var outIntSlots = new SortedSet<int>();
        var usedRegs = new SortedSet<int>();
        var body = new StringBuilder(bc.Length * 8);
        var tempId = 0;
        var instCount = 0;
        var diCursor = 0;
        var ip = 0;

        static string FmtF(float v)
        {
            if (!float.IsFinite(v)) return "0.0f";
            var s = v.ToString("G9", CultureInfo.InvariantCulture);
            if (!s.Contains('.') && !s.Contains('E') && !s.Contains('e')) s += ".0";
            return s + "f";
        }

        static string FmtI(int v) => v == int.MinValue ? "(-2147483647 - 1)" : v.ToString(CultureInfo.InvariantCulture);

        uint GetCbWord(ushort byteIdx)
        {
            var w = byteIdx >> 2;
            return (uint)w < (uint)cbUints.Length ? cbUints[w] : 0u;
        }

        var globalSize = 32;
        var systemSize = program.UsesHeader640 ? 64 : 48;
        var ownerSize = program.IsUe5 ? 512 : 496;
        var headerSize = globalSize + systemSize + ownerSize + 32;
        var hasInterp = program.HasInterpolationParameters && program.ParamStore.ParameterData.Length >= 2;
        var extData = program.ParamStore.ParameterData;
        var extHalf = hasInterp ? extData.Length / 2 : 0;
        var prevHeaderStart = hasInterp ? headerSize + extHalf : -1;

        static (string NormType, int CompCount) NormalizeUserType(string typeName)
        {
            if (string.IsNullOrEmpty(typeName) || typeName.Contains("DataInterface", StringComparison.OrdinalIgnoreCase))
                return ("", 0);
            if (typeName.Contains("Float", StringComparison.OrdinalIgnoreCase)) return ("Float", 1);
            if (typeName.Contains("Bool", StringComparison.OrdinalIgnoreCase)) return ("Bool", 1);
            if (typeName.Contains("Int", StringComparison.OrdinalIgnoreCase)) return ("Int", 1);
            if (typeName.Contains("Vector2", StringComparison.OrdinalIgnoreCase)) return ("Vector2", 2);
            if (typeName.Contains("LinearColor", StringComparison.OrdinalIgnoreCase)) return ("LinearColor", 4);
            if (typeName.Contains("Vector4", StringComparison.OrdinalIgnoreCase)) return ("Vector4", 4);
            if (typeName.Contains("Quat", StringComparison.OrdinalIgnoreCase)) return ("Quat", 4);
            if (typeName.EndsWith("Position", StringComparison.OrdinalIgnoreCase)) return ("Position", 3);
            if (typeName.Contains("Vector3", StringComparison.OrdinalIgnoreCase) || typeName.EndsWith("Vector", StringComparison.OrdinalIgnoreCase))
                return ("Vector3", 3);
            return ("", 0);
        }

        static string MakeSafeUserPin(string name)
        {
            var sb = new StringBuilder("VM_User_", name.Length + 8);
            foreach (var ch in name)
                sb.Append(char.IsLetterOrDigit(ch) || ch == '_' ? ch : '_');
            return sb.ToString();
        }

        // Map User.* (and PREV_User.*) parameter store byte offsets into exact BuildConstantBuffer word indices.
        var userCbWords = new Dictionary<int, (string Name, string PinName, string NormType, int CompIdx, int CompCount)>();
        var usedUserInputs = new Dictionary<string, LiftedUserInput>(StringComparer.OrdinalIgnoreCase);
        if (extData.Length > 0 && program.ParamStore.Entries.Count > 0)
        {
            foreach (var entry in program.ParamStore.Entries.Values)
            {
                var baseName = entry.Name.StartsWith("PREV_", StringComparison.OrdinalIgnoreCase)
                    ? entry.Name[5..]
                    : entry.Name;
                if (!baseName.StartsWith("User.", StringComparison.OrdinalIgnoreCase))
                    continue;
                var (normType, compCount) = NormalizeUserType(entry.TypeName);
                if (compCount == 0 || entry.Offset < 0)
                    continue;
                var pinName = MakeSafeUserPin(baseName);
                for (int c = 0; c < compCount; c++)
                {
                    var extOff = entry.Offset + c * 4;
                    if (extOff < 0 || extOff + 4 > extData.Length) continue;
                    var cbOff = (!hasInterp || extOff < extHalf)
                        ? headerSize + extOff
                        : headerSize * 2 + extOff;
                    userCbWords[cbOff >> 2] = (baseName, pinName, normType, c, compCount);
                }
            }
        }

        string? TryMapUserParamCbWord(int wordIdx, bool asFloat)
        {
            if (!userCbWords.TryGetValue(wordIdx, out var u))
                return null;
            if (!usedUserInputs.ContainsKey(u.Name))
                usedUserInputs[u.Name] = new LiftedUserInput { Name = u.Name, PinName = u.PinName, NiagaraType = u.NormType };
            if (u.CompCount == 1)
            {
                if (u.NormType == "Bool")
                {
                    var expr = $"({u.PinName} ? -1 : 0)";
                    return asFloat ? $"asfloat({expr})" : expr;
                }
                if (u.NormType == "Int")
                    return asFloat ? $"asfloat({u.PinName})" : u.PinName;
                return asFloat ? u.PinName : $"asint({u.PinName})";
            }
            var ch = "xyzw"[Math.Clamp(u.CompIdx, 0, 3)];
            return asFloat ? $"{u.PinName}.{ch}" : $"asint({u.PinName}.{ch})";
        }

        string? TryMapEngineCbWord(int wordIdx, bool asFloat)
        {
            // Match primary header [0..headerSize) and optional interpolated previous header [prevHeaderStart..prevHeaderStart+headerSize).
            var byteOff = wordIdx << 2;
            var rel = -1;
            if (byteOff >= 0 && byteOff < headerSize) rel = byteOff;
            else if (prevHeaderStart >= 0 && byteOff >= prevHeaderStart && byteOff < prevHeaderStart + headerSize) rel = byteOff - prevHeaderStart;
            if (rel < 0) return null;

            string FWrap(string expr) => asFloat ? expr : $"asint({expr})";
            string IWrap(string expr) => asFloat ? $"asfloat({expr})" : expr;

            if (rel == 0) return FWrap("In_DeltaTime");
            if (rel == 4) return FWrap("(In_DeltaTime > 1e-6f ? (1.0f / In_DeltaTime) : 0.0f)");
            if (rel is 8 or 12) return FWrap("In_Time");

            var sysBase = globalSize;
            if (rel == sysBase + 12) return FWrap("VM_SystemAge");

            var ownBase = globalSize + systemSize;
            if (rel >= ownBase && rel < ownBase + 64)
            {
                var k = (rel - ownBase) >> 2;
                return FWrap($"VM_OwnerL2W[{k >> 2}][{k & 3}]");
            }
            if (rel >= ownBase + 64 && rel < ownBase + 128)
            {
                var k = (rel - (ownBase + 64)) >> 2;
                return FWrap($"VM_OwnerW2L[{k >> 2}][{k & 3}]");
            }
            if (rel >= ownBase + 384 && rel < ownBase + 400)
            {
                var c = "xyzw"[(rel - (ownBase + 384)) >> 2];
                return FWrap($"VM_OwnerRot.{c}");
            }
            if (rel >= ownBase + 400 && rel < ownBase + 412)
            {
                var c = "xyz"[(rel - (ownBase + 400)) >> 2];
                return FWrap($"VM_OwnerPos.{c}");
            }
            if (rel == ownBase + 412) return FWrap("1.0f");
            if (rel >= ownBase + 432 && rel < ownBase + 444)
                return FWrap($"VM_OwnerXAxis.{"xyz"[(rel - (ownBase + 432)) >> 2]}");
            if (rel >= ownBase + 448 && rel < ownBase + 460)
                return FWrap($"VM_OwnerYAxis.{"xyz"[(rel - (ownBase + 448)) >> 2]}");
            if (rel >= ownBase + 464 && rel < ownBase + 476)
                return FWrap($"VM_OwnerZAxis.{"xyz"[(rel - (ownBase + 464)) >> 2]}");
            if (rel >= ownBase + 480 && rel < ownBase + 492)
                return FWrap($"VM_OwnerScale.{"xyz"[(rel - (ownBase + 480)) >> 2]}");

            var emBase = globalSize + systemSize + ownerSize;
            if (rel == emBase + 0) return IWrap("VM_EmitterNumParticles");
            if (rel == emBase + 4) return IWrap("VM_EmitterTotalSpawned");
            if (rel == emBase + 8) return FWrap("VM_EmitterSpawnScale");
            if (rel == emBase + 12) return FWrap("VM_EmitterAge");
            if (rel is var er && (er == emBase + 16 || er == emBase + 20)) return IWrap("VM_EmitterSeed");
            return null;
        }

        string OpF(bool isConst, ushort idx)
        {
            if (!isConst) { usedRegs.Add(idx); return $"rF_{idx}"; }
            var mapped = TryMapEngineCbWord(idx >> 2, asFloat: true) ?? TryMapUserParamCbWord(idx >> 2, asFloat: true);
            if (mapped is not null) return mapped;
            return FmtF(BitConverter.UInt32BitsToSingle(GetCbWord(idx)));
        }

        string OpI(bool isConst, ushort idx)
        {
            if (!isConst) { usedRegs.Add(idx); return $"rI_{idx}"; }
            var mapped = TryMapEngineCbWord(idx >> 2, asFloat: false) ?? TryMapUserParamCbWord(idx >> 2, asFloat: false);
            if (mapped is not null) return mapped;
            return FmtI(unchecked((int)GetCbWord(idx)));
        }

        string OpU(bool isConst, ushort idx)
        {
            if (!isConst) { usedRegs.Add(idx); return $"asuint(rI_{idx})"; }
            var mapped = TryMapEngineCbWord(idx >> 2, asFloat: false) ?? TryMapUserParamCbWord(idx >> 2, asFloat: false);
            if (mapped is not null) return $"asuint({mapped})";
            return $"0x{GetCbWord(idx):X8}u";
        }

        void SetF(StringBuilder sb, ushort dst, string expr) { usedRegs.Add(dst); sb.AppendLine($"  rF_{dst} = {expr}; rI_{dst} = asint(rF_{dst});"); }
        void SetI(StringBuilder sb, ushort dst, string expr) { usedRegs.Add(dst); sb.AppendLine($"  rI_{dst} = {expr}; rF_{dst} = asfloat(rI_{dst});"); }

        static void EmitHash3(StringBuilder sb, string dstVar, string px, string py, string pz)
        {
            sb.AppendLine($"  {{ float3 _hp = frac(float3({px},{py},{pz}) * float3(0.1031f,0.1030f,0.0973f)); _hp += dot(_hp, _hp.yxz + 33.33f); {dstVar} = frac((_hp.x + _hp.y) * _hp.z); }}");
        }

        void EmitValueNoise3(StringBuilder sb, string dstVar, string px, string py, string pz)
        {
            var ni = $"_ni_{tempId++}";
            var nf = $"_nf_{tempId++}";
            var nh = $"_nh_{tempId++}";
            sb.AppendLine($"  float3 {ni} = floor(float3({px},{py},{pz})); float3 {nf} = frac(float3({px},{py},{pz})); {nf} = {nf}*{nf}*(3.0f-2.0f*{nf}); float {nh}000,{nh}100,{nh}010,{nh}110,{nh}001,{nh}101,{nh}011,{nh}111;");
            EmitHash3(sb, $"{nh}000", $"{ni}.x", $"{ni}.y", $"{ni}.z");
            EmitHash3(sb, $"{nh}100", $"{ni}.x+1.0f", $"{ni}.y", $"{ni}.z");
            EmitHash3(sb, $"{nh}010", $"{ni}.x", $"{ni}.y+1.0f", $"{ni}.z");
            EmitHash3(sb, $"{nh}110", $"{ni}.x+1.0f", $"{ni}.y+1.0f", $"{ni}.z");
            EmitHash3(sb, $"{nh}001", $"{ni}.x", $"{ni}.y", $"{ni}.z+1.0f");
            EmitHash3(sb, $"{nh}101", $"{ni}.x+1.0f", $"{ni}.y", $"{ni}.z+1.0f");
            EmitHash3(sb, $"{nh}011", $"{ni}.x", $"{ni}.y+1.0f", $"{ni}.z+1.0f");
            EmitHash3(sb, $"{nh}111", $"{ni}.x+1.0f", $"{ni}.y+1.0f", $"{ni}.z+1.0f");
            sb.AppendLine($"  float {dstVar} = lerp(lerp(lerp({nh}000,{nh}100,{nf}.x),lerp({nh}010,{nh}110,{nf}.x),{nf}.y),lerp(lerp({nh}001,{nh}101,{nf}.x),lerp({nh}011,{nh}111,{nf}.x),{nf}.y),{nf}.z);");
        }

        void EmitCurlNoise3(StringBuilder sb, string dstVar, string px, string py, string pz)
        {
            var e = "0.05f";
            var nx1 = $"_nx1_{tempId++}"; var nx2 = $"_nx2_{tempId++}"; var nx3 = $"_nx3_{tempId++}"; var nx4 = $"_nx4_{tempId++}";
            var ny1 = $"_ny1_{tempId++}"; var ny2 = $"_ny2_{tempId++}"; var ny3 = $"_ny3_{tempId++}"; var ny4 = $"_ny4_{tempId++}";
            var nz1 = $"_nz1_{tempId++}"; var nz2 = $"_nz2_{tempId++}"; var nz3 = $"_nz3_{tempId++}"; var nz4 = $"_nz4_{tempId++}";
            EmitValueNoise3(sb, nx1, $"({px})+31.7f", $"({py})+47.3f+{e}", $"({pz})+19.1f");
            EmitValueNoise3(sb, nx2, $"({px})+31.7f", $"({py})+47.3f-{e}", $"({pz})+19.1f");
            EmitValueNoise3(sb, nx3, $"({px})+71.3f", $"({py})+13.9f", $"({pz})+59.7f+{e}");
            EmitValueNoise3(sb, nx4, $"({px})+71.3f", $"({py})+13.9f", $"({pz})+59.7f-{e}");
            EmitValueNoise3(sb, ny1, $"({px})", $"({py})", $"({pz})+{e}");
            EmitValueNoise3(sb, ny2, $"({px})", $"({py})", $"({pz})-{e}");
            EmitValueNoise3(sb, ny3, $"({px})+31.7f+{e}", $"({py})+47.3f", $"({pz})+19.1f");
            EmitValueNoise3(sb, ny4, $"({px})+31.7f-{e}", $"({py})+47.3f", $"({pz})+19.1f");
            EmitValueNoise3(sb, nz1, $"({px})+71.3f+{e}", $"({py})+13.9f", $"({pz})+59.7f");
            EmitValueNoise3(sb, nz2, $"({px})+71.3f-{e}", $"({py})+13.9f", $"({pz})+59.7f");
            EmitValueNoise3(sb, nz3, $"({px})", $"({py})+{e}", $"({pz})");
            EmitValueNoise3(sb, nz4, $"({px})", $"({py})-{e}", $"({pz})");
            sb.AppendLine($"  float3 {dstVar} = float3(({nx1}-{nx2})-({nx3}-{nx4}), ({ny1}-{ny2})-({ny3}-{ny4}), ({nz1}-{nz2})-({nz3}-{nz4})) * 10.0f;");
        }

        // Materialize curve LUT samples as scalar piecewise-linear segments (VectorVM HLSLcc forbids local arrays).
        (float[] Vals, int Count, float MinT, float MaxT) GetCurveLutData(NiagaraDataInterfaceRuntime? di, int stride)
        {
            if (di is not null && di.UseLut && di.ShaderLut.Length >= stride)
                return (di.ShaderLut, di.ShaderLut.Length / stride, di.LutMinTime, di.LutMaxTime);
            const int samples = 64;
            var vals = new float[samples * stride];
            for (int s = 0; s < samples; s++)
            {
                float t = s / (float)(samples - 1);
                if (stride == 1) vals[s] = di?.SampleCurve1(t) ?? 1f;
                else if (stride == 2) { var v = di?.SampleCurve2(t) ?? Vector2.Zero; vals[s * 2] = v.X; vals[s * 2 + 1] = v.Y; }
                else if (stride == 3) { var v = di?.SampleCurve3(t) ?? Vector3.Zero; vals[s * 3] = v.X; vals[s * 3 + 1] = v.Y; vals[s * 3 + 2] = v.Z; }
                else { var v = di?.SampleCurve4(t) ?? Vector4.One; vals[s * 4] = v.X; vals[s * 4 + 1] = v.Y; vals[s * 4 + 2] = v.Z; vals[s * 4 + 3] = v.W; }
            }
            return (vals, samples, 0f, 1f);
        }

        void EmitCurveChannelSample(StringBuilder sb, ushort dstReg, float[] vals, int count, int stride, int ch, string normTVar)
        {
            if (count <= 1) { SetF(sb, dstReg, FmtF(vals[ch])); return; }
            float minV = float.MaxValue, maxV = float.MinValue;
            for (int i = 0; i < count; i++)
            {
                float v = vals[i * stride + ch];
                if (!float.IsFinite(v)) v = 0f;
                if (v < minV) minV = v;
                if (v > maxV) maxV = v;
            }
            float eps = MathF.Max(1e-4f, (maxV - minV) * 2e-3f);
            if (maxV - minV <= 1e-5f) { SetF(sb, dstReg, FmtF(vals[ch])); return; }

            // Simplify curve into piecewise-linear breakpoints (greedy max-error).
            var pts = new List<int> { 0 };
            int start = 0;
            while (start < count - 1)
            {
                int bestEnd = start + 1;
                for (int end = count - 1; end > start + 1; end--)
                {
                    float v0 = vals[start * stride + ch];
                    float v1 = vals[end * stride + ch];
                    bool ok = true;
                    for (int k = start + 1; k < end; k++)
                    {
                        float alpha = (k - start) / (float)(end - start);
                        float interp = v0 + (v1 - v0) * alpha;
                        if (MathF.Abs(vals[k * stride + ch] - interp) > eps) { ok = false; break; }
                    }
                    if (ok) { bestEnd = end; break; }
                }
                pts.Add(bestEnd);
                start = bestEnd;
            }

            // Exact continuous piecewise-linear telescoping sum: zero branches, zero arrays, O(segments) in VectorVM.
            var lv = $"_lv_{tempId++}";
            sb.AppendLine($"  float {lv} = {FmtF(vals[ch])};");
            for (int s = 0; s < pts.Count - 1; s++)
            {
                int i0 = pts[s], i1 = pts[s + 1];
                float v0 = vals[i0 * stride + ch];
                float v1 = vals[i1 * stride + ch];
                float dv = v1 - v0;
                if (MathF.Abs(dv) <= 1e-6f) continue;
                float t0 = i0 / (float)(count - 1);
                float t1 = i1 / (float)(count - 1);
                float invSpan = 1f / MathF.Max(1e-6f, t1 - t0);
                sb.AppendLine($"  {lv} += {FmtF(dv)} * saturate(({normTVar} - {FmtF(t0)}) * {FmtF(invSpan)});");
            }
            SetF(sb, dstReg, lv);
        }

        void EmitCurveSample(StringBuilder sb, NiagaraDataInterfaceRuntime? di, int stride, string tExpr, ushort[] outRegs)
        {
            var (vals, count, minT, maxT) = GetCurveLutData(di, stride);
            var span = MathF.Max(1e-6f, maxT - minT);
            var normT = $"_lt_{tempId++}";
            sb.AppendLine($"  float {normT} = saturate(({tExpr} - {FmtF(minT)}) * {FmtF(1f / span)});");
            for (int c = 0; c < stride; c++)
                EmitCurveChannelSample(sb, outRegs[c], vals, count, stride, c, normT);
        }

        void EmitFloatArrayGet(StringBuilder sb, float[] arr, int stride, int comp, string idxExpr, ushort dstReg)
        {
            var count = stride > 0 ? arr.Length / stride : 0;
            if (count == 0) { SetF(sb, dstReg, "0.0f"); return; }
            bool allSame = true;
            float first = arr[comp];
            for (int i = 1; i < count; i++)
                if (MathF.Abs(arr[i * stride + comp] - first) > 1e-7f) { allSame = false; break; }
            if (allSame || count == 1) { SetF(sb, dstReg, FmtF(first)); return; }
            var ai = $"_ai_{tempId++}";
            var av = $"_av_{tempId++}";
            sb.AppendLine($"  int {ai} = clamp({idxExpr}, 0, {count - 1});");
            sb.AppendLine($"  float {av} = {FmtF(first)};");
            for (int i = 1; i < count; i++)
            {
                float dv = arr[i * stride + comp] - arr[(i - 1) * stride + comp];
                if (MathF.Abs(dv) <= 1e-7f) continue;
                sb.AppendLine($"  {av} += ({ai} >= {i}) ? {FmtF(dv)} : 0.0f;");
            }
            SetF(sb, dstReg, av);
        }

        void EmitIntArrayGet(StringBuilder sb, int[] arr, string idxExpr, ushort dstReg)
        {
            if (arr.Length == 0) { SetI(sb, dstReg, "0"); return; }
            bool allSame = true;
            for (int i = 1; i < arr.Length; i++)
                if (arr[i] != arr[0]) { allSame = false; break; }
            if (allSame || arr.Length == 1) { SetI(sb, dstReg, FmtI(arr[0])); return; }
            var ai = $"_ai_{tempId++}";
            var av = $"_avi_{tempId++}";
            sb.AppendLine($"  int {ai} = clamp({idxExpr}, 0, {arr.Length - 1});");
            sb.AppendLine($"  int {av} = {FmtI(arr[0])};");
            for (int i = 1; i < arr.Length; i++)
            {
                int dv = arr[i] - arr[i - 1];
                if (dv == 0) continue;
                sb.AppendLine($"  {av} += ({ai} >= {i}) ? {FmtI(dv)} : 0;");
            }
            SetI(sb, dstReg, av);
        }

        while (ip < bc.Length)
        {
            var op = bc[ip++];
            if (op == 0) break;
            instCount++;

            byte R8() => ip < bc.Length ? bc[ip++] : (byte)0;
            ushort R16()
            {
                if (ip + 1 >= bc.Length) { ip = bc.Length; return 0; }
                var v = (ushort)(bc[ip] | (bc[ip + 1] << 8));
                ip += 2;
                return v;
            }

            switch (op)
            {
                case 7 or 8 or 9 or 10 or 11 or 12 or 13 or 14 or 15 or 16 or 17 or 18 or 19 or 20 or 21 or 23 or 24 or 26 or 27 or 32 or 33 or 35 or 36 or 51 or 52 or 53 or 54 or 64 or 70 or 71 or 72 or 73 or 74 or 75 or 76 or 95:
                {
                    var mask = R8(); var s0 = R16(); var dst = R16();
                    var c0 = (mask & 1) != 0;
                    switch (op)
                    {
                        case 7: SetF(body, dst, $"({OpF(c0, s0)} != 0.0f ? 1.0f / {OpF(c0, s0)} : 0.0f)"); break;
                        case 8: SetF(body, dst, $"({OpF(c0, s0)} > 0.0f ? rsqrt({OpF(c0, s0)}) : 0.0f)"); break;
                        case 9: SetF(body, dst, $"sqrt(max({OpF(c0, s0)}, 0.0f))"); break;
                        case 10: SetF(body, dst, $"(-({OpF(c0, s0)}))"); break;
                        case 11: SetF(body, dst, $"abs({OpF(c0, s0)})"); break;
                        case 12: SetF(body, dst, $"exp({OpF(c0, s0)})"); break;
                        case 13: SetF(body, dst, $"exp2({OpF(c0, s0)})"); break;
                        case 14: SetF(body, dst, $"({OpF(c0, s0)} > 0.0f ? log({OpF(c0, s0)}) : 0.0f)"); break;
                        case 15: SetF(body, dst, $"({OpF(c0, s0)} > 0.0f ? log2({OpF(c0, s0)}) : 0.0f)"); break;
                        case 16: SetF(body, dst, $"sin({OpF(c0, s0)})"); break;
                        case 17: SetF(body, dst, $"cos({OpF(c0, s0)})"); break;
                        case 18: SetF(body, dst, $"tan({OpF(c0, s0)})"); break;
                        case 19: SetF(body, dst, $"asin(clamp({OpF(c0, s0)}, -1.0f, 1.0f))"); break;
                        case 20: SetF(body, dst, $"acos(clamp({OpF(c0, s0)}, -1.0f, 1.0f))"); break;
                        case 21: SetF(body, dst, $"atan({OpF(c0, s0)})"); break;
                        case 23: SetF(body, dst, $"ceil({OpF(c0, s0)})"); break;
                        case 24: SetF(body, dst, $"floor({OpF(c0, s0)})"); break;
                        case 26: SetF(body, dst, $"frac({OpF(c0, s0)})"); break;
                        case 27: SetF(body, dst, $"trunc({OpF(c0, s0)})"); break;
                        case 32: SetF(body, dst, $"round({OpF(c0, s0)})"); break;
                        case 33: SetF(body, dst, $"(float)sign({OpF(c0, s0)})"); break;
                        case 35:
                            body.AppendLine("  _rng = _rng * 1664525 + 1013904223;");
                            SetF(body, dst, $"(((float)(_rng & 16777215) * (1.0f / 16777216.0f)) * {OpF(c0, s0)})");
                            break;
                        case 36: { var nv = $"_nv_{tempId++}"; EmitValueNoise3(body, nv, OpF(c0, s0), "0.0f", "0.0f"); SetF(body, dst, $"({nv} * 2.0f - 1.0f)"); break; }
                        case 51: SetI(body, dst, $"abs({OpI(c0, s0)})"); break;
                        case 52: SetI(body, dst, $"(-({OpI(c0, s0)}))"); break;
                        case 53: SetI(body, dst, $"sign({OpI(c0, s0)})"); break;
                        case 54:
                            body.AppendLine("  _rng = _rng * 1664525 + 1013904223;");
                            SetI(body, dst, $"({OpI(c0, s0)} > 0 ? ((_rng & 2147483647) - ((_rng & 2147483647) / {OpI(c0, s0)}) * {OpI(c0, s0)}) : 0)");
                            break;
                        case 64: SetI(body, dst, $"(~{OpI(c0, s0)})"); break;
                        case 70: SetI(body, dst, $"({OpI(c0, s0)} == 0 ? -1 : 0)"); break;
                        case 71: SetI(body, dst, $"(int){OpF(c0, s0)}"); break;
                        case 72: SetF(body, dst, $"(float){OpI(c0, s0)}"); break;
                        case 73: SetI(body, dst, $"({OpF(c0, s0)} != 0.0f ? -1 : 0)"); break;
                        case 74: SetF(body, dst, $"({OpI(c0, s0)} != 0 ? 1.0f : 0.0f)"); break;
                        case 75: SetI(body, dst, $"({OpI(c0, s0)} != 0 ? -1 : 0)"); break;
                        case 76: SetI(body, dst, $"({OpI(c0, s0)} != 0 ? 1 : 0)"); break;
                        case 95: SetF(body, dst, $"f16tof32({OpI(c0, s0)})"); break;
                    }
                    break;
                }
                case 1 or 2 or 3 or 4 or 22 or 25 or 29 or 30 or 31 or 34 or 37 or 38 or 39 or 40 or 41 or 42 or 44 or 45 or 46 or 47 or 49 or 50 or 55 or 56 or 57 or 58 or 59 or 60 or 61 or 62 or 63 or 65 or 66 or 67 or 68 or 69 or 89:
                {
                    var mask = R8(); var s0 = R16(); var s1 = R16(); var dst = R16();
                    var c0 = (mask & 1) != 0; var c1 = (mask & 2) != 0;
                    switch (op)
                    {
                        case 1: SetF(body, dst, $"({OpF(c0, s0)} + {OpF(c1, s1)})"); break;
                        case 2: SetF(body, dst, $"({OpF(c0, s0)} - {OpF(c1, s1)})"); break;
                        case 3: SetF(body, dst, $"({OpF(c0, s0)} * {OpF(c1, s1)})"); break;
                        case 4: SetF(body, dst, $"({OpF(c1, s1)} != 0.0f ? {OpF(c0, s0)} / {OpF(c1, s1)} : 0.0f)"); break;
                        case 22: SetF(body, dst, $"atan2({OpF(c0, s0)}, {OpF(c1, s1)})"); break;
                        case 25: SetF(body, dst, $"({OpF(c1, s1)} != 0.0f ? fmod({OpF(c0, s0)}, {OpF(c1, s1)}) : 0.0f)"); break;
                        case 29: SetF(body, dst, $"min({OpF(c0, s0)}, {OpF(c1, s1)})"); break;
                        case 30: SetF(body, dst, $"max({OpF(c0, s0)}, {OpF(c1, s1)})"); break;
                        case 31: SetF(body, dst, $"pow(max(0.0f, {OpF(c0, s0)}), {OpF(c1, s1)})"); break;
                        case 34: SetF(body, dst, $"({OpF(c0, s0)} >= {OpF(c1, s1)} ? 1.0f : 0.0f)"); break;
                        case 37: SetI(body, dst, $"({OpF(c0, s0)} < {OpF(c1, s1)} ? -1 : 0)"); break;
                        case 38: SetI(body, dst, $"({OpF(c0, s0)} <= {OpF(c1, s1)} ? -1 : 0)"); break;
                        case 39: SetI(body, dst, $"({OpF(c0, s0)} > {OpF(c1, s1)} ? -1 : 0)"); break;
                        case 40: SetI(body, dst, $"({OpF(c0, s0)} >= {OpF(c1, s1)} ? -1 : 0)"); break;
                        case 41: SetI(body, dst, $"({OpF(c0, s0)} == {OpF(c1, s1)} ? -1 : 0)"); break;
                        case 42: SetI(body, dst, $"({OpF(c0, s0)} != {OpF(c1, s1)} ? -1 : 0)"); break;
                        case 44: SetI(body, dst, $"({OpI(c0, s0)} + {OpI(c1, s1)})"); break;
                        case 45: SetI(body, dst, $"({OpI(c0, s0)} - {OpI(c1, s1)})"); break;
                        case 46: SetI(body, dst, $"({OpI(c0, s0)} * {OpI(c1, s1)})"); break;
                        case 47:
                        {
                            var num = OpI(c0, s0);
                            var den = OpI(c1, s1);
                            if (den is "0" or "0u" or "-0") SetI(body, dst, "0");
                            else SetI(body, dst, $"((int)({den}) != 0 ? (int)({num}) / ((int)({den}) != 0 ? (int)({den}) : 1) : 0)");
                            break;
                        }
                        case 49: SetI(body, dst, $"min({OpI(c0, s0)}, {OpI(c1, s1)})"); break;
                        case 50: SetI(body, dst, $"max({OpI(c0, s0)}, {OpI(c1, s1)})"); break;
                        case 55: SetI(body, dst, $"({OpI(c0, s0)} < {OpI(c1, s1)} ? -1 : 0)"); break;
                        case 56: SetI(body, dst, $"({OpI(c0, s0)} <= {OpI(c1, s1)} ? -1 : 0)"); break;
                        case 57: SetI(body, dst, $"({OpI(c0, s0)} > {OpI(c1, s1)} ? -1 : 0)"); break;
                        case 58: SetI(body, dst, $"({OpI(c0, s0)} >= {OpI(c1, s1)} ? -1 : 0)"); break;
                        case 59: SetI(body, dst, $"({OpI(c0, s0)} == {OpI(c1, s1)} ? -1 : 0)"); break;
                        case 60: SetI(body, dst, $"({OpI(c0, s0)} != {OpI(c1, s1)} ? -1 : 0)"); break;
                        case 61: SetI(body, dst, $"({OpI(c0, s0)} & {OpI(c1, s1)})"); break;
                        case 62: SetI(body, dst, $"({OpI(c0, s0)} | {OpI(c1, s1)})"); break;
                        case 63: SetI(body, dst, $"({OpI(c0, s0)} ^ {OpI(c1, s1)})"); break;
                        case 65: SetI(body, dst, $"({OpI(c0, s0)} << ({OpI(c1, s1)} & 31))"); break;
                        case 66:
                        {
                            var v = $"_rsx_{tempId++}";
                            var k = $"_rsk_{tempId++}";
                            body.AppendLine($"  int {v} = {OpI(c0, s0)}; int {k} = ({OpI(c1, s1)} & 31);");
                            SetI(body, dst, $"({k} == 0 ? {v} : (({v} >> {k}) & (2147483647 >> ({k} - 1))))");
                            break;
                        }
                        case 67: SetI(body, dst, $"(({OpI(c0, s0)} != 0 && {OpI(c1, s1)} != 0) ? -1 : 0)"); break;
                        case 68: SetI(body, dst, $"(({OpI(c0, s0)} != 0 || {OpI(c1, s1)} != 0) ? -1 : 0)"); break;
                        case 69: SetI(body, dst, $"((({OpI(c0, s0)} != 0) != ({OpI(c1, s1)} != 0)) ? -1 : 0)"); break;
                        case 89: { var nv = $"_nv_{tempId++}"; EmitValueNoise3(body, nv, OpF(c0, s0), OpF(c1, s1), "0.0f"); SetF(body, dst, $"({nv} * 2.0f - 1.0f)"); break; }
                    }
                    break;
                }
                case 5 or 6 or 28 or 43 or 48 or 90:
                {
                    var mask = R8(); var s0 = R16(); var s1 = R16(); var s2 = R16(); var dst = R16();
                    var c0 = (mask & 1) != 0; var c1 = (mask & 2) != 0; var c2 = (mask & 4) != 0;
                    switch (op)
                    {
                        case 5: SetF(body, dst, $"({OpF(c0, s0)} * {OpF(c1, s1)} + {OpF(c2, s2)})"); break;
                        case 6: SetF(body, dst, $"lerp({OpF(c0, s0)}, {OpF(c1, s1)}, {OpF(c2, s2)})"); break;
                        case 28: SetF(body, dst, $"clamp({OpF(c0, s0)}, {OpF(c1, s1)}, {OpF(c2, s2)})"); break;
                        case 43: SetI(body, dst, $"({OpI(c0, s0)} != 0 ? {OpI(c1, s1)} : {OpI(c2, s2)})"); break;
                        case 48: SetI(body, dst, $"clamp({OpI(c0, s0)}, {OpI(c1, s1)}, {OpI(c2, s2)})"); break;
                        case 90: { var nv = $"_nv_{tempId++}"; EmitValueNoise3(body, nv, OpF(c0, s0), OpF(c1, s1), OpF(c2, s2)); SetF(body, dst, $"({nv} * 2.0f - 1.0f)"); break; }
                    }
                    break;
                }
                case 77 or 80: // inputdata_float
                {
                    var dsIdx = R16(); var inReg = R16(); var dst = R16();
                    if (dsIdx == 0) { inFloatSlots.Add(inReg); SetF(body, dst, $"in_f{inReg}"); }
                    else SetF(body, dst, "0.0f");
                    break;
                }
                case 78 or 81: // inputdata_int32
                {
                    var dsIdx = R16(); var inReg = R16(); var dst = R16();
                    if (dsIdx == 0) { inIntSlots.Add(inReg); SetI(body, dst, $"in_i{inReg}"); }
                    else SetI(body, dst, "0");
                    break;
                }
                case 79 or 82: // inputdata_half
                {
                    var dsIdx = R16(); var inReg = R16(); var dst = R16();
                    SetF(body, dst, dsIdx == 0 ? $"in_f{inReg}" : "0.0f");
                    if (dsIdx == 0) inFloatSlots.Add(inReg);
                    break;
                }
                case 83 or 85: // outputdata_float / half
                {
                    var mask = R8(); var dsIdx = R16(); _ = R16(); var src = R16(); var dstAttr = R16();
                    if (dsIdx == 0)
                    {
                        outFloatSlots.Add(dstAttr);
                        body.AppendLine($"  out_f{dstAttr} = {OpF((mask & 1) != 0, src)};");
                    }
                    break;
                }
                case 84: // outputdata_int32
                {
                    var mask = R8(); var dsIdx = R16(); _ = R16(); var src = R16(); var dstAttr = R16();
                    if (dsIdx == 0)
                    {
                        outIntSlots.Add(dstAttr);
                        body.AppendLine($"  out_i{dstAttr} = {OpI((mask & 1) != 0, src)};");
                    }
                    break;
                }
                case 86: // acquireindex
                {
                    var mask = R8(); var dsIdx = R16(); var validOp = R16(); var dst = R16();
                    if (dsIdx == 0)
                        body.AppendLine($"  _vm_alive = ({OpI((mask & 1) != 0, validOp)} != 0);");
                    SetI(body, dst, "0");
                    break;
                }
                case 87: // external_func_call
                {
                    var funcIdx = program.UsesU16ExtFuncIdx ? (int)R16() : R8();
                    if (funcIdx >= program.ExternalFunctions.Length) { skipReason = "bad_ext_idx"; return null; }
                    var fInfo = program.ExternalFunctions[funcIdx];
                    var inArgs = new string[fInfo.InputParamLocations.Length];
                    var inArgsI = new string[fInfo.InputParamLocations.Length];
                    var inArgsU = new string[fInfo.InputParamLocations.Length];
                    for (int a = 0; a < inArgs.Length; a++)
                    {
                        var raw = R16();
                        var isReg = (raw & 0x8000) != 0;
                        var idx = (ushort)(raw & 0x7FFF);
                        inArgs[a] = OpF(!isReg, idx);
                        inArgsI[a] = OpI(!isReg, idx);
                        inArgsU[a] = OpU(!isReg, idx);
                    }
                    var outRegs = new ushort[fInfo.NumOutputs];
                    for (int o = 0; o < outRegs.Length; o++)
                        outRegs[o] = (ushort)(R16() & 0x7FFF);

                    var diIdx = diCursor++;
                    var di = ResolveDi(fInfo.OwnerName, diIdx);
                    var fn = fInfo.Name ?? "";
                    if (fn.Contains("SampleColorCurve", StringComparison.OrdinalIgnoreCase) && inArgs.Length >= 1 && outRegs.Length >= 4)
                    {
                        EmitCurveSample(body, di, 4, inArgs[0], outRegs);
                    }
                    else if (fn.Contains("SampleVectorCurve", StringComparison.OrdinalIgnoreCase) && inArgs.Length >= 1 && outRegs.Length >= 3)
                    {
                        EmitCurveSample(body, di, 3, inArgs[0], outRegs);
                    }
                    else if (fn.Contains("SampleVector2DCurve", StringComparison.OrdinalIgnoreCase) && inArgs.Length >= 1 && outRegs.Length >= 2)
                    {
                        EmitCurveSample(body, di, 2, inArgs[0], outRegs);
                    }
                    else if ((fn.Contains("SampleCurve", StringComparison.OrdinalIgnoreCase) || fn.Contains("SampleFloatCurve", StringComparison.OrdinalIgnoreCase)) && inArgs.Length >= 1 && outRegs.Length >= 1)
                    {
                        EmitCurveSample(body, di, 1, inArgs[0], outRegs);
                    }
                    else if (IsArrayLengthFunc(fn) && IsSupportedArrayDi(di) && outRegs.Length >= 1)
                    {
                        SetI(body, outRegs[0], di!.ArrayElementCount.ToString(CultureInfo.InvariantCulture));
                    }
                    else if (IsArrayGetFunc(fn) && IsSupportedArrayDi(di) && inArgsI.Length >= 1 && outRegs.Length >= 1)
                    {
                        if (di!.IsIntArray)
                            EmitIntArrayGet(body, di.IntArray, inArgsI[0], outRegs[0]);
                        else
                        {
                            var lanes = Math.Min(di.ArrayStride, outRegs.Length);
                            for (int c = 0; c < lanes; c++)
                                EmitFloatArrayGet(body, di.FloatArray, di.ArrayStride, c, inArgsI[0], outRegs[c]);
                        }
                    }
                    else if (fn.Contains("GetNumMeshes", StringComparison.OrdinalIgnoreCase) && outRegs.Length >= 1)
                    {
                        SetI(body, outRegs[0], Math.Max(1, meshVariantCount).ToString(CultureInfo.InvariantCulture));
                    }
                    else if (fn.Contains("FastPathDot4", StringComparison.OrdinalIgnoreCase) && inArgs.Length >= 8 && outRegs.Length >= 1)
                    {
                        SetF(body, outRegs[0], $"({inArgs[0]}*{inArgs[4]}+{inArgs[1]}*{inArgs[5]}+{inArgs[2]}*{inArgs[6]}+{inArgs[3]}*{inArgs[7]})");
                    }
                    else if (fn.Contains("TransformPosition", StringComparison.OrdinalIgnoreCase) && inArgs.Length >= 19 && outRegs.Length >= 3)
                    {
                        SetF(body, outRegs[0], $"({inArgs[16]}*{inArgs[0]}+{inArgs[17]}*{inArgs[4]}+{inArgs[18]}*{inArgs[8]}+{inArgs[12]})");
                        SetF(body, outRegs[1], $"({inArgs[16]}*{inArgs[1]}+{inArgs[17]}*{inArgs[5]}+{inArgs[18]}*{inArgs[9]}+{inArgs[13]})");
                        SetF(body, outRegs[2], $"({inArgs[16]}*{inArgs[2]}+{inArgs[17]}*{inArgs[6]}+{inArgs[18]}*{inArgs[10]}+{inArgs[14]})");
                    }
                    else if (fn.Contains("TransformVector", StringComparison.OrdinalIgnoreCase) && inArgs.Length >= 19 && outRegs.Length >= 3)
                    {
                        SetF(body, outRegs[0], $"({inArgs[16]}*{inArgs[0]}+{inArgs[17]}*{inArgs[4]}+{inArgs[18]}*{inArgs[8]})");
                        SetF(body, outRegs[1], $"({inArgs[16]}*{inArgs[1]}+{inArgs[17]}*{inArgs[5]}+{inArgs[18]}*{inArgs[9]})");
                        SetF(body, outRegs[2], $"({inArgs[16]}*{inArgs[2]}+{inArgs[17]}*{inArgs[6]}+{inArgs[18]}*{inArgs[10]})");
                    }
                    else if (fn.Contains("MatrixToQuaternion", StringComparison.OrdinalIgnoreCase) && inArgs.Length >= 12 && outRegs.Length >= 4)
                    {
                        var mq = $"_mq_{tempId++}";
                        var m00 = inArgs[0]; var m01 = inArgs[1]; var m02 = inArgs[2];
                        var m10 = inArgs[4]; var m11 = inArgs[5]; var m12 = inArgs[6];
                        var m20 = inArgs[8]; var m21 = inArgs[9]; var m22 = inArgs[10];
                        body.AppendLine($"  float {mq}x=0.0f,{mq}y=0.0f,{mq}z=0.0f,{mq}w=1.0f;");
                        body.AppendLine($"  {{ float _m00={m00},_m01={m01},_m02={m02},_m10={m10},_m11={m11},_m12={m12},_m20={m20},_m21={m21},_m22={m22}; float _tr=_m00+_m11+_m22;");
                        body.AppendLine($"     float _s0=sqrt(max(_tr+1.0f,1e-6f))*2.0f; float _s1=sqrt(max(1.0f+_m00-_m11-_m22,1e-6f))*2.0f; float _s2=sqrt(max(1.0f+_m11-_m00-_m22,1e-6f))*2.0f; float _s3=sqrt(max(1.0f+_m22-_m00-_m11,1e-6f))*2.0f;");
                        body.AppendLine($"     float _w0=(_tr>0.0f)?1.0f:0.0f; float _w1=(1.0f-_w0)*((_m00>_m11&&_m00>_m22)?1.0f:0.0f); float _w2=(1.0f-_w0-_w1)*((_m11>_m22)?1.0f:0.0f); float _w3=1.0f-_w0-_w1-_w2;");
                        body.AppendLine($"     {mq}x=_w0*((_m12-_m21)/_s0)+_w1*(0.25f*_s1)+_w2*((_m10+_m01)/_s2)+_w3*((_m20+_m02)/_s3);");
                        body.AppendLine($"     {mq}y=_w0*((_m20-_m02)/_s0)+_w1*((_m10+_m01)/_s1)+_w2*(0.25f*_s2)+_w3*((_m21+_m12)/_s3);");
                        body.AppendLine($"     {mq}z=_w0*((_m01-_m10)/_s0)+_w1*((_m20+_m02)/_s1)+_w2*((_m21+_m12)/_s2)+_w3*(0.25f*_s3);");
                        body.AppendLine($"     {mq}w=_w0*(0.25f*_s0)+_w1*((_m12-_m21)/_s1)+_w2*((_m20-_m02)/_s2)+_w3*((_m01-_m10)/_s3);");
                        body.AppendLine($"     float _il=1.0f/max(sqrt({mq}x*{mq}x+{mq}y*{mq}y+{mq}z*{mq}z+{mq}w*{mq}w),1e-6f); {mq}x*=_il; {mq}y*=_il; {mq}z*=_il; {mq}w*=_il; }}");
                        SetF(body, outRegs[0], $"{mq}x");
                        SetF(body, outRegs[1], $"{mq}y");
                        SetF(body, outRegs[2], $"{mq}z");
                        SetF(body, outRegs[3], $"{mq}w");
                    }
                    else if (inArgs.Length >= 3 && outRegs.Length >= 3)
                    {
                        var cn = $"_cn_{tempId++}";
                        EmitCurlNoise3(body, cn, inArgs[0], inArgs[1], inArgs[2]);
                        SetF(body, outRegs[0], $"{cn}.x");
                        SetF(body, outRegs[1], $"{cn}.y");
                        SetF(body, outRegs[2], $"{cn}.z");
                    }
                    break;
                }
                case 88: { var dst = R16(); SetI(body, dst, "ExecIndex()"); break; }
                case 91: _ = R16(); break;
                case 92: break;
                case 93: _ = R16(); _ = R16(); _ = R16(); break;
                case 94:
                {
                    _ = R16(); var dstId = R16(); var dstTag = R16();
                    SetI(body, dstId, "in_uid");
                    SetI(body, dstTag, "1");
                    break;
                }
                case 96: { var m = R8(); var s = R16(); var d = R16(); SetF(body, d, $"((float)ExecIndex() + {OpF((m & 1) != 0, s)})"); break; }
                case 97: { var m = R8(); var s = R16(); var d = R16(); SetI(body, d, $"(ExecIndex() + {OpI((m & 1) != 0, s)})"); break; }
                default:
                    skipReason = $"unsupported_op:{op}";
                    return null;
            }
        }

        // Resolve float/int dataset slot -> UE5 attribute name
        string ResolveAttr(int reg, bool isInt)
        {
            if (layout is not null)
            {
                foreach (var v in layout.Variables)
                {
                    if (!isInt && v.FloatCount > 0 && reg >= v.FloatStart && reg < v.FloatStart + v.FloatCount)
                    {
                        var off = reg - v.FloatStart;
                        return v.FloatCount == 1 ? v.Name : $"{v.Name}.{"xyzw"[Math.Clamp(off, 0, 3)]}";
                    }
                    if (isInt && v.IntCount > 0 && reg >= v.IntStart && reg < v.IntStart + v.IntCount)
                    {
                        var off = reg - v.IntStart;
                        return v.IntCount == 1 ? v.Name : $"{v.Name}.{"xyzw"[Math.Clamp(off, 0, 3)]}";
                    }
                }
            }
            return isInt ? $"i{reg}" : $"f{reg}";
        }

        var hlsl = new StringBuilder();
        hlsl.AppendLine($"// Lifted by UExplorer NiagaraVmHlslLifter ({stage}: {instCount} ops, {bc.Length}B, scalarized)");
        foreach (var reg in usedRegs)
            hlsl.AppendLine($"float rF_{reg} = 0.0f; int rI_{reg} = 0;");
        hlsl.AppendLine("int _rng = (in_uid * 747796405 + (-1403630843) + 1);");
        hlsl.AppendLine("bool _vm_alive = true;");
        foreach (var s in outFloatSlots) hlsl.AppendLine($"out_f{s} = {(inFloatSlots.Contains(s) ? $"in_f{s}" : "0.0f")};");
        foreach (var s in outIntSlots) hlsl.AppendLine($"out_i{s} = {(inIntSlots.Contains(s) ? $"in_i{s}" : "0")};");
        hlsl.Append(body);

        return new LiftedScript
        {
            Stage = stage,
            Hlsl = hlsl.ToString(),
            InstructionCount = instCount,
            ExternalFuncs = program.ExternalFunctions.Select(f => $"{f.OwnerName}.{f.Name}").ToList(),
            Inputs = inFloatSlots.Select(s => new LiftedPin { Name = $"in_f{s}", NiagaraType = "float", AttributeName = ResolveAttr(s, false), SlotKey = $"f{s}" })
                .Concat(inIntSlots.Select(s => new LiftedPin { Name = $"in_i{s}", NiagaraType = "int", AttributeName = ResolveAttr(s, true), SlotKey = $"i{s}" })).ToList(),
            Outputs = outFloatSlots.Select(s => new LiftedPin { Name = $"out_f{s}", NiagaraType = "float", AttributeName = ResolveAttr(s, false), SlotKey = $"f{s}" })
                .Concat(outIntSlots.Select(s => new LiftedPin { Name = $"out_i{s}", NiagaraType = "int", AttributeName = ResolveAttr(s, true), SlotKey = $"i{s}" })).ToList(),
            UserInputs = usedUserInputs.Values.OrderBy(u => u.Name, StringComparer.OrdinalIgnoreCase).ToList(),
        };
    }
}
