using System.Buffers.Binary;
using System.Numerics;
using System.Text;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets;
using CUE4Parse.UE4.Assets.Exports.Material;
using CUE4Parse.UE4.Assets.Exports.Texture;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Objects.UObject;
using CUE4Parse.UE4.Versions;
using Serilog;

namespace UExplorer.Rendering;

/// <summary>
/// Parses pre-UE 4.25 (UE 4.18–4.24) cooked <c>FMaterialShaderMap</c> inline data from a material's <c>.uexp</c>
/// and resolves shader bytecode from <see cref="NativeShaderLibrary"/> by 20-byte SHA-1 output hash.
/// Also deserializes and evaluates <c>FUniformExpressionSet</c> (<c>FMaterialUniformExpression*</c>) directly into
/// the <c>Material</c> constant buffer byte layout so scalar/vector/texture parameters and MI overrides work accurately.
/// </summary>
public static class LegacyMaterialShaderReader
{
    public sealed record LegacyParamInfo(
        string Name,
        EMaterialParameterAssociation Association,
        int Index);

    public sealed record LegacyTexExpr(
        int TextureIndex,
        LegacyParamInfo? Param,
        ESamplerSourceMode SamplerSource = ESamplerSourceMode.SSM_FromTextureAsset);

    public abstract record LegacyExpr;
    private sealed record ConstExpr(Vector4 Value) : LegacyExpr;
    private sealed record ScalarParamExpr(LegacyParamInfo Param, float DefaultValue) : LegacyExpr;
    private sealed record VecParamExpr(LegacyParamInfo Param, Vector4 DefaultValue) : LegacyExpr;
    private sealed record SwizzleExpr(LegacyExpr X, int R, int G, int B, int A, int NumElements) : LegacyExpr;
    private sealed record FoldedMathExpr(LegacyExpr A, LegacyExpr B, byte Op) : LegacyExpr;
    private sealed record TrigMathExpr(LegacyExpr X, LegacyExpr? Y, byte Op) : LegacyExpr;
    private sealed record AppendVecExpr(LegacyExpr A, LegacyExpr B, int NumA) : LegacyExpr;
    private sealed record BinaryOpExpr(string Op, LegacyExpr A, LegacyExpr B) : LegacyExpr;
    private sealed record ClampExpr(LegacyExpr X, LegacyExpr Min, LegacyExpr Max) : LegacyExpr;
    private sealed record UnaryOpExpr(string Op, LegacyExpr X) : LegacyExpr;
    private sealed record TexPropExpr(int TextureIndex, int Prop) : LegacyExpr;
    private sealed record ZeroExpr(string Kind) : LegacyExpr;

    public sealed class LegacyUniformData
    {
        public required IReadOnlyList<LegacyExpr> VectorExpressions { get; init; }
        public required IReadOnlyList<LegacyExpr> ScalarExpressions { get; init; }
        public required IReadOnlyList<LegacyTexExpr> Tex2DExpressions { get; init; }
        public required IReadOnlyList<LegacyTexExpr> CubeExpressions { get; init; }
        public required IReadOnlyList<LegacyTexExpr> VolumeExpressions { get; init; }
        public required IReadOnlyList<(LegacyParamInfo Info, float DefaultValue)> ScalarParameters { get; init; }
        public required IReadOnlyList<(LegacyParamInfo Info, Vector4 DefaultValue)> VectorParameters { get; init; }
        public required IReadOnlyList<FGuid> ParameterCollections { get; init; }
        public IReadOnlyList<FPackageIndex> FallbackTextures { get; init; } = [];

        public NativeMaterialUniforms.Result Evaluate(
            Func<string?, EMaterialParameterAssociation, int, float?, float> scalarLookup,
            Func<string?, EMaterialParameterAssociation, int, Vector4?, Vector4> vectorLookup,
            Func<string?, EMaterialParameterAssociation, int, int, Vector3> texSizeLookup)
        {
            var vecCount = VectorExpressions.Count;
            var scalarBytes = ScalarExpressions.Count * 4;
            var totalSize = Math.Max(16, ((vecCount * 16 + scalarBytes) + 15) & ~15);
            var buf = new byte[totalSize];
            var evaluated = new List<(int Offset, Vector4 Value, string Source)>(vecCount + ScalarExpressions.Count);

            for (var i = 0; i < vecCount; i++)
            {
                var v = Eval(VectorExpressions[i], scalarLookup, vectorLookup, texSizeLookup);
                var off = i * 16;
                BinaryPrimitives.WriteSingleLittleEndian(buf.AsSpan(off, 4), v.X);
                BinaryPrimitives.WriteSingleLittleEndian(buf.AsSpan(off + 4, 4), v.Y);
                BinaryPrimitives.WriteSingleLittleEndian(buf.AsSpan(off + 8, 4), v.Z);
                BinaryPrimitives.WriteSingleLittleEndian(buf.AsSpan(off + 12, 4), v.W);
                evaluated.Add((off, v, VectorExpressions[i].GetType().Name));
            }

            var scalarBase = vecCount * 16;
            for (var i = 0; i < ScalarExpressions.Count; i++)
            {
                var s = Eval(ScalarExpressions[i], scalarLookup, vectorLookup, texSizeLookup).X;
                var off = scalarBase + i * 4;
                BinaryPrimitives.WriteSingleLittleEndian(buf.AsSpan(off, 4), s);
                evaluated.Add((off, new Vector4(s, s, s, s), ScalarExpressions[i].GetType().Name));
            }

            return new NativeMaterialUniforms.Result(buf, evaluated, false);
        }

        public (UTexture?[] Textures, ESamplerSourceMode?[] SamplerSources, string?[] ParamNames) ResolveResourceLayout(
            Func<int, UTexture?> byTexIndex,
            Func<string, EMaterialParameterAssociation, int, int, UTexture?> byParam)
        {
            var allTex = new List<LegacyTexExpr>(Tex2DExpressions.Count + CubeExpressions.Count + VolumeExpressions.Count);
            allTex.AddRange(Tex2DExpressions);
            allTex.AddRange(CubeExpressions);
            allTex.AddRange(VolumeExpressions);

            var slotCount = allTex.Count * 2 + 2;
            var textures = new UTexture?[slotCount];
            var samplers = new ESamplerSourceMode?[slotCount];
            var paramNames = new string?[slotCount];

            for (var i = 0; i < allTex.Count; i++)
            {
                var entry = allTex[i];
                var slot = i * 2;
                if (entry.Param is { Name: { Length: > 0 } name } p && name != "None")
                {
                    textures[slot] = byParam(name, p.Association, p.Index, entry.TextureIndex);
                    paramNames[slot] = name;
                }
                else
                {
                    textures[slot] = byTexIndex(entry.TextureIndex);
                }
                samplers[slot + 1] = entry.SamplerSource;
            }
            if (slotCount >= 2)
            {
                samplers[slotCount - 2] = ESamplerSourceMode.SSM_Wrap_WorldGroupSettings;
                samplers[slotCount - 1] = ESamplerSourceMode.SSM_Clamp_WorldGroupSettings;
            }
            return (textures, samplers, paramNames);
        }

        private Vector4 Eval(
            LegacyExpr expr,
            Func<string?, EMaterialParameterAssociation, int, float?, float> scalarLookup,
            Func<string?, EMaterialParameterAssociation, int, Vector4?, Vector4> vectorLookup,
            Func<string?, EMaterialParameterAssociation, int, int, Vector3> texSizeLookup)
        {
            return expr switch
            {
                ConstExpr c => c.Value,
                ScalarParamExpr sp => Splat(scalarLookup(sp.Param.Name, sp.Param.Association, sp.Param.Index, sp.DefaultValue)),
                VecParamExpr vp => vectorLookup(vp.Param.Name, vp.Param.Association, vp.Param.Index, vp.DefaultValue),
                SwizzleExpr sw => ApplySwizzle(Eval(sw.X, scalarLookup, vectorLookup, texSizeLookup), sw),
                FoldedMathExpr fm => ApplyFolded(
                    Eval(fm.A, scalarLookup, vectorLookup, texSizeLookup),
                    Eval(fm.B, scalarLookup, vectorLookup, texSizeLookup),
                    fm.Op),
                TrigMathExpr tm => ApplyTrig(
                    Eval(tm.X, scalarLookup, vectorLookup, texSizeLookup),
                    tm.Y is not null ? Eval(tm.Y, scalarLookup, vectorLookup, texSizeLookup) : Vector4.Zero,
                    tm.Op),
                AppendVecExpr ap => ApplyAppend(
                    Eval(ap.A, scalarLookup, vectorLookup, texSizeLookup),
                    Eval(ap.B, scalarLookup, vectorLookup, texSizeLookup),
                    ap.NumA),
                BinaryOpExpr bo => ApplyBinary(
                    bo.Op,
                    Eval(bo.A, scalarLookup, vectorLookup, texSizeLookup),
                    Eval(bo.B, scalarLookup, vectorLookup, texSizeLookup)),
                ClampExpr cl => Vector4.Clamp(
                    Eval(cl.X, scalarLookup, vectorLookup, texSizeLookup),
                    Eval(cl.Min, scalarLookup, vectorLookup, texSizeLookup),
                    Eval(cl.Max, scalarLookup, vectorLookup, texSizeLookup)),
                UnaryOpExpr uo => ApplyUnary(uo.Op, Eval(uo.X, scalarLookup, vectorLookup, texSizeLookup)),
                TexPropExpr tp => EvalTexProp(tp, texSizeLookup),
                _ => Vector4.Zero
            };
        }

        private Vector4 EvalTexProp(TexPropExpr tp, Func<string?, EMaterialParameterAssociation, int, int, Vector3> texSizeLookup)
        {
            string? name = null;
            var assoc = EMaterialParameterAssociation.GlobalParameter;
            var pIdx = -1;
            foreach (var t in Tex2DExpressions)
                if (t.TextureIndex == tp.TextureIndex && t.Param is { } p) { name = p.Name; assoc = p.Association; pIdx = p.Index; break; }
            var sz = texSizeLookup(name, assoc, pIdx, tp.TextureIndex);
            var w = sz.X > 0 ? sz.X : 1024f;
            var h = sz.Y > 0 ? sz.Y : 1024f;
            return tp.Prop == 0
                ? new Vector4(w, h, 0f, 0f)
                : new Vector4(1f / w, 1f / h, 0f, 0f);
        }

        private static Vector4 Splat(float v) => new(v, v, v, v);

        private static float Lane(Vector4 v, int i) => i switch { 0 => v.X, 1 => v.Y, 2 => v.Z, 3 => v.W, _ => 0f };

        private static Vector4 ApplySwizzle(Vector4 v, SwizzleExpr sw)
        {
            var r = sw.R >= 0 ? Lane(v, sw.R) : 0f;
            var g = sw.G >= 0 ? Lane(v, sw.G) : (sw.NumElements == 1 ? r : 0f);
            var b = sw.B >= 0 ? Lane(v, sw.B) : (sw.NumElements == 1 ? r : 0f);
            var a = sw.A >= 0 ? Lane(v, sw.A) : (sw.NumElements == 1 ? r : 0f);
            return new Vector4(r, g, b, a);
        }

        private static Vector4 ApplyFolded(Vector4 a, Vector4 b, byte op) => op switch
        {
            0 => a + b,
            1 => a - b,
            2 => a * b,
            3 => new Vector4(SafeDiv(a.X, b.X), SafeDiv(a.Y, b.Y), SafeDiv(a.Z, b.Z), SafeDiv(a.W, b.W)),
            4 => Splat(Vector4.Dot(a, b)),
            _ => a
        };

        private static float SafeDiv(float a, float b) => MathF.Abs(b) > 1e-30f ? a / b : 0f;

        private static Vector4 ApplyTrig(Vector4 x, Vector4 y, byte op) => op switch
        {
            0 => new Vector4(MathF.Sin(x.X), MathF.Sin(x.Y), MathF.Sin(x.Z), MathF.Sin(x.W)),
            1 => new Vector4(MathF.Cos(x.X), MathF.Cos(x.Y), MathF.Cos(x.Z), MathF.Cos(x.W)),
            2 => new Vector4(MathF.Tan(x.X), MathF.Tan(x.Y), MathF.Tan(x.Z), MathF.Tan(x.W)),
            3 => new Vector4(MathF.Asin(Math.Clamp(x.X, -1f, 1f)), MathF.Asin(Math.Clamp(x.Y, -1f, 1f)), MathF.Asin(Math.Clamp(x.Z, -1f, 1f)), MathF.Asin(Math.Clamp(x.W, -1f, 1f))),
            4 => new Vector4(MathF.Acos(Math.Clamp(x.X, -1f, 1f)), MathF.Acos(Math.Clamp(x.Y, -1f, 1f)), MathF.Acos(Math.Clamp(x.Z, -1f, 1f)), MathF.Acos(Math.Clamp(x.W, -1f, 1f))),
            5 => new Vector4(MathF.Atan(x.X), MathF.Atan(x.Y), MathF.Atan(x.Z), MathF.Atan(x.W)),
            6 => new Vector4(MathF.Atan2(x.X, y.X), MathF.Atan2(x.Y, y.Y), MathF.Atan2(x.Z, y.Z), MathF.Atan2(x.W, y.W)),
            _ => x
        };

        private static Vector4 ApplyAppend(Vector4 a, Vector4 b, int numA)
        {
            var r = numA >= 1 ? a.X : b.X;
            var g = numA >= 2 ? a.Y : Lane(b, 1 - numA);
            var bl = numA >= 3 ? a.Z : Lane(b, 2 - numA);
            var al = numA >= 4 ? a.W : Lane(b, 3 - numA);
            return new Vector4(r, g, bl, al);
        }

        private static Vector4 ApplyBinary(string op, Vector4 a, Vector4 b) => op switch
        {
            "Max" => Vector4.Max(a, b),
            "Min" => Vector4.Min(a, b),
            "Fmod" => new Vector4(
                b.X != 0 ? a.X % b.X : 0f,
                b.Y != 0 ? a.Y % b.Y : 0f,
                b.Z != 0 ? a.Z % b.Z : 0f,
                b.W != 0 ? a.W % b.W : 0f),
            "Dot" => Splat(Vector4.Dot(a, b)),
            _ => a
        };

        private static Vector4 ApplyUnary(string op, Vector4 x) => op switch
        {
            "Abs" => Vector4.Abs(x),
            "Floor" => new Vector4(MathF.Floor(x.X), MathF.Floor(x.Y), MathF.Floor(x.Z), MathF.Floor(x.W)),
            "Ceil" => new Vector4(MathF.Ceiling(x.X), MathF.Ceiling(x.Y), MathF.Ceiling(x.Z), MathF.Ceiling(x.W)),
            "Frac" => new Vector4(x.X - MathF.Floor(x.X), x.Y - MathF.Floor(x.Y), x.Z - MathF.Floor(x.Z), x.W - MathF.Floor(x.W)),
            "Saturate" => Vector4.Clamp(x, Vector4.Zero, Vector4.One),
            "Sqrt" => new Vector4(MathF.Sqrt(MathF.Max(0f, x.X)), MathF.Sqrt(MathF.Max(0f, x.Y)), MathF.Sqrt(MathF.Max(0f, x.Z)), MathF.Sqrt(MathF.Max(0f, x.W))),
            "Sign" => new Vector4(MathF.Sign(x.X), MathF.Sign(x.Y), MathF.Sign(x.Z), MathF.Sign(x.W)),
            "Log2" => new Vector4(MathF.Log2(MathF.Max(1e-30f, x.X)), MathF.Log2(MathF.Max(1e-30f, x.Y)), MathF.Log2(MathF.Max(1e-30f, x.Z)), MathF.Log2(MathF.Max(1e-30f, x.W))),
            "Log10" => new Vector4(MathF.Log10(MathF.Max(1e-30f, x.X)), MathF.Log10(MathF.Max(1e-30f, x.Y)), MathF.Log10(MathF.Max(1e-30f, x.Z)), MathF.Log10(MathF.Max(1e-30f, x.W))),
            "Length" => Splat(x.Length()),
            "Normalize" => x.LengthSquared() > 1e-20f ? Vector4.Normalize(x) : Vector4.Zero,
            "Sine" => new Vector4(MathF.Sin(x.X), MathF.Sin(x.Y), MathF.Sin(x.Z), MathF.Sin(x.W)),
            "Cosine" => new Vector4(MathF.Cos(x.X), MathF.Cos(x.Y), MathF.Cos(x.Z), MathF.Cos(x.W)),
            "Round" => new Vector4(MathF.Round(x.X), MathF.Round(x.Y), MathF.Round(x.Z), MathF.Round(x.W)),
            "Truncate" => new Vector4(MathF.Truncate(x.X), MathF.Truncate(x.Y), MathF.Truncate(x.Z), MathF.Truncate(x.W)),
            _ => x
        };
    }

    public static bool TryResolve(UMaterial root, IFileProvider provider, out IReadOnlyList<NativeMaterialShaders> results)
    {
        results = [];
        var game = provider.Versions.Game;
        if (game >= EGame.GAME_UE4_25 || root.Owner is not Package pkg)
            return false;

        var uexpPath = ResolveUexpPath(pkg.Name);
        if (!provider.TryGetGameFile(uexpPath, out var gf) || !gf.TryRead(out var bytes) || bytes.Length < 64)
            return false;

        var lib = NativeShaderLibrary.For(provider);
        var names = FindNameTable(bytes, out var searchFrom);
        if (names.Count == 0)
        {
            names = pkg.NameMap.Select(n => n.Name ?? string.Empty).ToList();
            searchFrom = 0;
        }
        if (lib.LibraryNames.Count == 0)
            return TryResolveInlineZlib(bytes, root, names, searchFrom, game, pkg, out results);

        // Collect unique shaders referenced by 20-byte SHA-1 output hash (prefer SM5 over SM4)
        var seenSm5 = new HashSet<string>(StringComparer.Ordinal);
        var seenSm4 = new HashSet<string>(StringComparer.Ordinal);
        var sm5Entries = new List<NativeShaderEntry>();
        var sm4Entries = new List<NativeShaderEntry>();
        var resourceIdx = 0;

        for (var i = searchFrom; i <= bytes.Length - 20; i++)
        {
            var hb = new byte[20];
            Buffer.BlockCopy(bytes, i, hb, 0, 20);
            if (!lib.TryGetShaderByHash(new FSHAHash(hb), out var code, out var libName) || code is null)
                continue;

            var isSm5 = libName.Contains("SM5", StringComparison.OrdinalIgnoreCase);
            var isSm4 = !isSm5 && libName.Contains("SM4", StringComparison.OrdinalIgnoreCase);
            if (!isSm5 && !isSm4)
                continue;

            var hex = Convert.ToHexString(hb);
            var seen = isSm5 ? seenSm5 : seenSm4;
            if (!seen.Add(hex))
            {
                i += 19;
                continue;
            }

            var vfType = ReadFNameChecked(bytes, i + 0x30, names) ?? "(unknown VF)";
            var shaderType = ReadFNameChecked(bytes, i + 0x4C, names) ?? "(unknown type)";
            DxbcContainer? container = DxbcContainer.TryFind(code, out var found) ? found : null;
            string? unrealBindings = null;
            if (container is not null)
            {
                try { unrealBindings = UnrealD3D11ShaderInfo.Parse(code, found).Describe(); }
                catch { }
            }

            var entry = new NativeShaderEntry
            {
                ShaderType = shaderType,
                VertexFactory = vfType,
                Pipeline = string.Empty,
                ResourceIndex = resourceIdx++,
                Code = code,
                Container = container,
                UnrealBindings = unrealBindings,
                Status = container switch
                {
                    null => ENativeShaderStatus.Missing,
                    { Kind: ENativeBytecodeKind.Dxil } => ENativeShaderStatus.RequiresD3D12,
                    _ => ENativeShaderStatus.Extracted
                }
            };
            (isSm5 ? sm5Entries : sm4Entries).Add(entry);
            i += 19;
        }

        if (sm5Entries.Count == 0 && sm4Entries.Count == 0)
            return false;

        var legacyUniforms = TryParseUniformExpressionSet(bytes, searchFrom, root.Name, names, game, pkg);
        var list = new List<NativeMaterialShaders>(2);
        if (sm5Entries.Count > 0)
        {
            list.Add(new NativeMaterialShaders
            {
                Platform = "SP_PCD3D_SM5",
                Source = "legacy-ushaderbytecode",
                Shaders = sm5Entries,
                LegacyUniforms = legacyUniforms
            });
        }
        if (sm4Entries.Count > 0 && sm5Entries.Count == 0)
        {
            list.Add(new NativeMaterialShaders
            {
                Platform = "SP_PCD3D_SM4",
                Source = "legacy-ushaderbytecode",
                Shaders = sm4Entries,
                LegacyUniforms = legacyUniforms
            });
        }
        results = list;
        return list.Count > 0;
    }

    private static bool TryResolveInlineZlib(
        byte[] bytes,
        UMaterial root,
        List<string> names,
        int searchFrom,
        EGame game,
        Package pkg,
        out IReadOnlyList<NativeMaterialShaders> results)
    {
        results = [];
        static int IndexOfAscii(byte[] hay, string needle, int start)
        {
            var nb = Encoding.ASCII.GetBytes(needle);
            for (var i = start; i <= hay.Length - nb.Length; i++)
                if (hay.AsSpan(i, nb.Length).SequenceEqual(nb)) return i;
            return -1;
        }

        // Prefer PCD3D_SM5 section; fall back to PCD3D_SM4 when SM5 is absent (UE 4.11-4.18 inline shader maps).
        var sm5Start = IndexOfAscii(bytes, "PCD3D_SM5", 0);
        var sm4Start = IndexOfAscii(bytes, "PCD3D_SM4", 0);
        var isSm5 = sm5Start >= 0;
        var secStart = isSm5 ? sm5Start : sm4Start;
        if (secStart < 0)
            return false;

        var secEnd = bytes.Length;
        if (isSm5 && sm4Start > sm5Start)
            secEnd = sm4Start;
        else
        {
            foreach (var nextPlat in (ReadOnlySpan<string>) ["PCD3D_ES", "OPENGL", "GLSL", "SF_VULKAN", "SF_METAL"])
            {
                var hit = IndexOfAscii(bytes, nextPlat, secStart + 16);
                if (hit > secStart && hit < secEnd) secEnd = hit;
            }
        }

        var entries = new List<NativeShaderEntry>();
        var resIdx = 0;
        for (var i = Math.Max(secStart, 12); i < secEnd - 4; i++)
        {
            if (bytes[i] != 0x78 || (bytes[i + 1] != 0x9C && bytes[i + 1] != 0xDA && bytes[i + 1] != 0x01))
                continue;
            var uncompLen = BitConverter.ToInt64(bytes, i - 12);
            var compLen = BitConverter.ToInt32(bytes, i - 4);
            if (uncompLen is < 64 or > 4_000_000 || compLen is < 16 || i + compLen > bytes.Length)
                continue;

            byte[] raw;
            try
            {
                using var ms = new MemoryStream(bytes, i, compLen);
                using var zs = new System.IO.Compression.ZLibStream(ms, System.IO.Compression.CompressionMode.Decompress);
                using var outMs = new MemoryStream((int) uncompLen);
                zs.CopyTo(outMs);
                raw = outMs.ToArray();
            }
            catch
            {
                continue;
            }
            if (raw.Length != uncompLen || !DxbcContainer.TryFind(raw, out var container))
                continue;

            string? bindings = null;
            var hasMatCb = false;
            var hasViewCb = false;
            try
            {
                var info = UnrealD3D11ShaderInfo.Parse(raw, container);
                bindings = info.Describe();
                hasMatCb = info.UniformBufferNames.Any(n => n.Equals("Material", StringComparison.OrdinalIgnoreCase));
                hasViewCb = info.UniformBufferNames.Any(n => n.Equals("View", StringComparison.OrdinalIgnoreCase));
            }
            catch { }

            // Classify stage directly from the DXBC SHEX/SHDR chunk version word (hi16: 0=PS, 1=VS).
            var isPs = container.Stage == ENativeShaderStage.Pixel;
            var stageTag = isPs
                ? (hasMatCb && hasViewCb ? "TBasePassPSFNoLightMapPolicy" : (hasMatCb ? "TMaterialPS" : "TInlinePS"))
                : (hasMatCb ? "TBasePassVSFNoLightMapPolicy" : "TInlineVS");
            // Check nearby bytes for an FName shader type if available.
            var vf = ReadFNameChecked(bytes, i - 28, names) ?? "FLocalVertexFactory";
            entries.Add(new NativeShaderEntry
            {
                ShaderType = stageTag,
                VertexFactory = vf,
                Pipeline = string.Empty,
                ResourceIndex = resIdx++,
                Code = raw,
                Container = container,
                UnrealBindings = bindings,
                Status = container.Kind == ENativeBytecodeKind.Dxil ? ENativeShaderStatus.RequiresD3D12 : ENativeShaderStatus.Extracted
            });
            i += compLen - 1;
        }

        if (entries.Count == 0)
            return false;

        var legacyUniforms = TryParseUniformExpressionSet(bytes, searchFrom, root.Name, names, game, pkg);
        results =
        [
            new NativeMaterialShaders
            {
                Platform = isSm5 ? "SP_PCD3D_SM5" : "SP_PCD3D_SM4",
                Source = "inline-zlib-uexp",
                Shaders = entries,
                LegacyUniforms = legacyUniforms
            }
        ];
        return true;
    }

    private static string ResolveUexpPath(string pkgName)
    {
        var clean = pkgName.TrimStart('/');
        if (clean.StartsWith("Game/", StringComparison.OrdinalIgnoreCase))
            clean = "FortniteGame/Content/" + clean[5..];
        if (clean.EndsWith(".uasset", StringComparison.OrdinalIgnoreCase) || clean.EndsWith(".umap", StringComparison.OrdinalIgnoreCase))
            return Path.ChangeExtension(clean, ".uexp");
        return clean + ".uexp";
    }

    private static string? ReadFNameChecked(byte[] b, int offset, List<string> names)
    {
        if (offset < 0 || offset + 8 > b.Length) return null;
        var idx = BitConverter.ToInt32(b, offset);
        var num = BitConverter.ToInt32(b, offset + 4);
        if (num < 0 || num > 65536 || idx < 0 || idx >= names.Count) return null;
        var name = names[idx];
        return string.IsNullOrEmpty(name) ? null : (num > 0 ? $"{name}_{num - 1}" : name);
    }

    private static List<string> FindNameTable(byte[] b, out int ntEnd)
    {
        ntEnd = 0;
        var firstHit = -1;
        foreach (var nd in (ReadOnlySpan<string>) ["FMaterialUniformExpression", "TBasePassPS", "TShadowDepth", "FLocalVertexFactory"])
        {
            var nb = Encoding.ASCII.GetBytes(nd);
            for (var i = 8; i <= b.Length - nb.Length; i++)
            {
                if (b.AsSpan(i, nb.Length).SequenceEqual(nb)) { firstHit = i; break; }
            }
            if (firstHit > 0) break;
        }
        if (firstHit < 8) return [];

        for (var slp = firstHit - 4; slp > 8 && firstHit - slp < 16384; slp--)
        {
            var sl = BitConverter.ToInt32(b, slp);
            if (sl is < 4 or >= 128 || slp + 4 + sl + 4 > b.Length || b[slp + 4 + sl - 1] != 0)
                continue;
            var cnt = BitConverter.ToInt32(b, slp - 4);
            if (cnt is < 5 or >= 4000)
                continue;
            var p = slp;
            var tmp = new List<string>(cnt);
            for (var k = 0; k < cnt && p + 8 <= b.Length; k++)
            {
                var l = BitConverter.ToInt32(b, p);
                p += 4;
                if (l <= 0 || l > 256 || p + l + 4 > b.Length || b[p + l - 1] != 0) { tmp.Clear(); break; }
                tmp.Add(Encoding.ASCII.GetString(b, p, l - 1));
                p += l + 4;
            }
            if (tmp.Count == cnt)
            {
                ntEnd = p;
                return tmp;
            }
        }
        return [];
    }

    private static string ReadFString(byte[] b, ref int p)
    {
        if (p + 4 > b.Length) return string.Empty;
        var len = BitConverter.ToInt32(b, p);
        p += 4;
        if (len == 0) return string.Empty;
        if (len > 0 && p + len <= b.Length)
        {
            var s = Encoding.ASCII.GetString(b, p, len - 1);
            p += len;
            return s;
        }
        if (len < 0)
        {
            var ulen = -len;
            if (p + ulen * 2 <= b.Length)
            {
                var s = Encoding.Unicode.GetString(b, p, (ulen - 1) * 2);
                p += ulen * 2;
                return s;
            }
        }
        return string.Empty;
    }

    private static (string Name, int Num) ReadFName(byte[] b, ref int p, List<string> names)
    {
        var idx = BitConverter.ToInt32(b, p);
        var num = BitConverter.ToInt32(b, p + 4);
        p += 8;
        if (idx < 0 || idx >= names.Count) return (string.Empty, num);
        var raw = names[idx];
        return (num > 0 ? $"{raw}_{num - 1}" : raw, num);
    }

    private static LegacyParamInfo ReadParamInfo(byte[] b, ref int p, List<string> names, EGame game)
    {
        var (name, _) = ReadFName(b, ref p, names);
        if (game < EGame.GAME_UE4_19)
            return new LegacyParamInfo(name, EMaterialParameterAssociation.GlobalParameter, -1);
        var assoc = (EMaterialParameterAssociation) b[p++];
        var idx = BitConverter.ToInt32(b, p);
        p += 4;
        return new LegacyParamInfo(name, assoc, idx);
    }

    private static LegacyUniformData? TryParseUniformExpressionSet(byte[] b, int searchFrom, string matName, List<string> names, EGame game, Package pkg)
    {
        if (string.IsNullOrEmpty(matName)) return null;
        var needle = Encoding.ASCII.GetBytes(matName + "\0");
        var pos = -1;
        for (var i = searchFrom; i <= b.Length - needle.Length; i++)
        {
            if (i >= 4 && BitConverter.ToInt32(b, i - 4) == needle.Length && b.AsSpan(i, needle.Length).SequenceEqual(needle))
            {
                pos = i + needle.Length;
                break;
            }
        }
        if (pos < 0) return null;

        try
        {
            if (game >= EGame.GAME_UE4_24)
                ReadFString(b, ref pos); // DebugDescription

            var scalars = new List<(LegacyParamInfo Info, float DefaultValue)>();
            var vectors = new List<(LegacyParamInfo Info, Vector4 DefaultValue)>();
            var vecExprs = new List<LegacyExpr>();
            var scaExprs = new List<LegacyExpr>();
            var tex2D = new List<LegacyTexExpr>();
            var cubes = new List<LegacyTexExpr>();
            var vols = new List<LegacyTexExpr>();
            var mpcs = new List<FGuid>();

            var nVec = BitConverter.ToInt32(b, pos); pos += 4;
            if (nVec < 0 || nVec > 4096) return null;
            for (var i = 0; i < nVec; i++)
            {
                if (!TryReadExpr(b, ref pos, names, game, scalars, vectors, out var e))
                {
                    Log.Debug("Legacy UE4 uniform vec[{Index}] parse stopped for {Material} ({Game}) @0x{Pos:X} ({Reason})", i, matName, game, pos, e);
                    return null;
                }
                vecExprs.Add(e);
            }

            var nSca = BitConverter.ToInt32(b, pos); pos += 4;
            if (nSca < 0 || nSca > 4096) return null;
            for (var i = 0; i < nSca; i++)
            {
                if (!TryReadExpr(b, ref pos, names, game, scalars, vectors, out var e))
                {
                    Log.Debug("Legacy UE4 uniform sca[{Index}] parse stopped for {Material} ({Game}) @0x{Pos:X} ({Reason})", i, matName, game, pos, e);
                    return null;
                }
                scaExprs.Add(e);
            }

            TryReadTexArray(b, ref pos, names, game, tex2D);
            TryReadTexArray(b, ref pos, names, game, cubes);
            if (game >= EGame.GAME_UE4_21)
                TryReadTexArray(b, ref pos, names, game, vols);
            // Skip external texture array if present and parse ParameterCollection GUIDs if aligned
            if (pos + 4 <= b.Length)
            {
                var nExt = BitConverter.ToInt32(b, pos);
                if (nExt >= 0 && nExt < 64)
                {
                    pos += 4;
                    for (var i = 0; i < nExt && pos + 16 <= b.Length; i++)
                    {
                        var (et, _) = ReadFName(b, ref pos, names);
                        if (!et.StartsWith("FMaterialUniformExpression", StringComparison.Ordinal)) break;
                        pos += 4; // SourceTextureIndex
                    }
                }
            }
            // Scan briefly up to next "Compiling " string for ParameterCollection GUID array (small count preceded by valid GUIDs)
            if (pos + 4 <= b.Length)
            {
                var scanEnd = Math.Min(b.Length, pos + 128);
                for (var p = pos; p + 4 <= scanEnd; p++)
                {
                    var cnt = BitConverter.ToInt32(b, p);
                    if (cnt is > 0 and <= 8 && p + 4 + cnt * 16 + 4 <= b.Length)
                    {
                        var after = p + 4 + cnt * 16;
                        if (after + 24 < b.Length && BitConverter.ToUInt32(b, after) <= 4)
                        {
                            for (var g = 0; g < cnt; g++)
                                mpcs.Add(new FGuid(
                                    BitConverter.ToUInt32(b, p + 4 + g * 16),
                                    BitConverter.ToUInt32(b, p + 4 + g * 16 + 4),
                                    BitConverter.ToUInt32(b, p + 4 + g * 16 + 8),
                                    BitConverter.ToUInt32(b, p + 4 + g * 16 + 12)));
                            break;
                        }
                    }
                }
            }

            var fallbackTextures = new List<FPackageIndex>();
            for (var i = 0; i < pkg.ImportMap.Length; i++)
            {
                var imp = pkg.ImportMap[i];
                var cls = imp.ClassName.Text;
                var nm = imp.ObjectName.Text;
                if (!nm.StartsWith("Default__", StringComparison.Ordinal) &&
                    cls.Contains("Texture", StringComparison.OrdinalIgnoreCase) &&
                    !cls.Contains("Expression", StringComparison.OrdinalIgnoreCase))
                {
                    fallbackTextures.Add(new FPackageIndex(pkg, -i - 1));
                }
            }

            return new LegacyUniformData
            {
                VectorExpressions = vecExprs,
                ScalarExpressions = scaExprs,
                Tex2DExpressions = tex2D,
                CubeExpressions = cubes,
                VolumeExpressions = vols,
                ScalarParameters = scalars,
                VectorParameters = vectors,
                ParameterCollections = mpcs,
                FallbackTextures = fallbackTextures
            };
        }
        catch (Exception e)
        {
            Log.Debug(e, "Legacy UE4 uniform expression parse failed for {Material} ({Game})", matName, game);
            return null;
        }
    }

    private static bool TryReadTexArray(byte[] b, ref int pos, List<string> names, EGame game, List<LegacyTexExpr> dest)
    {
        if (pos + 4 > b.Length) return false;
        var count = BitConverter.ToInt32(b, pos);
        if (count < 0 || count > 256) return false;
        pos += 4;
        for (var i = 0; i < count; i++)
        {
            if (pos + 12 > b.Length) return false;
            var save = pos;
            var (type, _) = ReadFName(b, ref pos, names);
            if (!type.StartsWith("FMaterialUniformExpression", StringComparison.Ordinal))
            {
                pos = save;
                return false;
            }
            if (type == "FMaterialUniformExpressionTextureParameter")
            {
                var info = ReadParamInfo(b, ref pos, names, game);
                var texIdx = BitConverter.ToInt32(b, pos); pos += 4;
                if (game >= EGame.GAME_UE4_24)
                    pos += 12; // ElementIndex(-1), Sampler/Value, padding
                else if (game >= EGame.GAME_UE4_17)
                    pos += 4; // Verified 24B (4.17) and 29B (4.19-4.23) including trailing 4 bytes
                dest.Add(new LegacyTexExpr(texIdx, info));
            }
            else if (type == "FMaterialUniformExpressionTexture")
            {
                var texIdx = BitConverter.ToInt32(b, pos); pos += 4;
                if (game >= EGame.GAME_UE4_24)
                    pos += 12; // Verified on 12.61 M_FORT_Masked_Water_01: 0x18 bytes total including FName
                else if (game >= EGame.GAME_UE4_17 && pos + 8 <= b.Length)
                {
                    // Peek whether next 8 bytes is a valid FMaterialUniformExpression FName; if not, skip ElementIndex/Value
                    var nextIdx = BitConverter.ToInt32(b, pos);
                    var nextNum = BitConverter.ToInt32(b, pos + 4);
                    if (!(nextNum == 0 && nextIdx >= 0 && nextIdx < names.Count && names[nextIdx].StartsWith("FMaterialUniformExpression", StringComparison.Ordinal)))
                        pos += 4;
                }
                dest.Add(new LegacyTexExpr(texIdx, null));
            }
            else
            {
                pos = save;
                return false;
            }
        }
        return true;
    }

    private static bool TryReadExpr(
        byte[] b,
        ref int p,
        List<string> names,
        EGame game,
        List<(LegacyParamInfo, float)> scalars,
        List<(LegacyParamInfo, Vector4)> vectors,
        out LegacyExpr expr,
        int depth = 0)
    {
        expr = new ZeroExpr("invalid");
        if (depth > 48 || p + 8 > b.Length) return false;
        var (type, _) = ReadFName(b, ref p, names);
        if (!type.StartsWith("FMaterialUniformExpression", StringComparison.Ordinal))
        {
            Log.Debug("Legacy UE4 non-expr FName '{Type}' ({Game}) @0x{Pos:X}", type, game, p - 8);
            return false;
        }

        switch (type)
        {
            case "FMaterialUniformExpressionVectorParameter":
            {
                var info = ReadParamInfo(b, ref p, names, game);
                var v = new Vector4(
                    BitConverter.ToSingle(b, p), BitConverter.ToSingle(b, p + 4),
                    BitConverter.ToSingle(b, p + 8), BitConverter.ToSingle(b, p + 12));
                p += 16;
                vectors.Add((info, v));
                expr = new VecParamExpr(info, v);
                return true;
            }
            case "FMaterialUniformExpressionScalarParameter":
            {
                var info = ReadParamInfo(b, ref p, names, game);
                var v = BitConverter.ToSingle(b, p);
                p += 4;
                scalars.Add((info, v));
                expr = new ScalarParamExpr(info, v);
                return true;
            }
            case "FMaterialUniformExpressionConstant":
            {
                var v = new Vector4(
                    BitConverter.ToSingle(b, p), BitConverter.ToSingle(b, p + 4),
                    BitConverter.ToSingle(b, p + 8), BitConverter.ToSingle(b, p + 12));
                p += 16 + 1; // Value + uint8 ValueType
                expr = new ConstExpr(v);
                return true;
            }
            case "FMaterialUniformExpressionComponentSwizzle":
            {
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var x, depth + 1)) return false;
                sbyte r = (sbyte) b[p++], g = (sbyte) b[p++], bl = (sbyte) b[p++], a = (sbyte) b[p++], n = (sbyte) b[p++];
                expr = new SwizzleExpr(x, r, g, bl, a, n);
                return true;
            }
            case "FMaterialUniformExpressionFoldedMath":
            {
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var a, depth + 1)) return false;
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var c, depth + 1)) return false;
                var op = b[p++];
                p += 4; // uint32 ValueType
                expr = new FoldedMathExpr(a, c, op);
                return true;
            }
            case "FMaterialUniformExpressionTrigMath":
            {
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var x, depth + 1)) return false;
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var yVal, depth + 1)) return false;
                var op = b[p++];
                expr = new TrigMathExpr(x, yVal, op);
                return true;
            }
            case "FMaterialUniformExpressionAppendVector":
            {
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var a, depth + 1)) return false;
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var c, depth + 1)) return false;
                var numA = BitConverter.ToInt32(b, p);
                p += 4;
                expr = new AppendVecExpr(a, c, numA);
                return true;
            }
            case "FMaterialUniformExpressionMax":
            case "FMaterialUniformExpressionMin":
            case "FMaterialUniformExpressionFmod":
            case "FMaterialUniformExpressionDot":
            {
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var a, depth + 1)) return false;
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var c, depth + 1)) return false;
                expr = new BinaryOpExpr(type[26..], a, c);
                return true;
            }
            case "FMaterialUniformExpressionClamp":
            {
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var x, depth + 1)) return false;
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var mn, depth + 1)) return false;
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var mx, depth + 1)) return false;
                expr = new ClampExpr(x, mn, mx);
                return true;
            }
            case "FMaterialUniformExpressionSquareRoot":
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var sqx, depth + 1)) return false;
                expr = new UnaryOpExpr("Sqrt", sqx);
                return true;
            case "FMaterialUniformExpressionAbs":
            case "FMaterialUniformExpressionFloor":
            case "FMaterialUniformExpressionCeil":
            case "FMaterialUniformExpressionFrac":
            case "FMaterialUniformExpressionSaturate":
            case "FMaterialUniformExpressionSqrt":
            case "FMaterialUniformExpressionSign":
            case "FMaterialUniformExpressionLog2":
            case "FMaterialUniformExpressionLog10":
            case "FMaterialUniformExpressionLength":
            case "FMaterialUniformExpressionNormalize":
            case "FMaterialUniformExpressionSine":
            case "FMaterialUniformExpressionCosine":
            case "FMaterialUniformExpressionRound":
            case "FMaterialUniformExpressionTruncate":
            {
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var x, depth + 1)) return false;
                expr = new UnaryOpExpr(type[26..], x);
                return true;
            }
            case "FMaterialUniformExpressionPeriodic":
            {
                if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var x, depth + 1)) return false;
                expr = new UnaryOpExpr("Frac", x);
                return true;
            }
            case "FMaterialUniformExpressionTextureParameter":
            {
                var info = ReadParamInfo(b, ref p, names, game);
                var texIdx = BitConverter.ToInt32(b, p); p += 4;
                if (game >= EGame.GAME_UE4_24)
                    p += 12;
                else if (game >= EGame.GAME_UE4_17)
                    p += 4;
                expr = new ZeroExpr($"TexParam:{info.Name}:{texIdx}");
                return true;
            }
            case "FMaterialUniformExpressionTexture":
            {
                var texIdx = BitConverter.ToInt32(b, p); p += 4;
                if (game >= EGame.GAME_UE4_24)
                    p += 12;
                else if (game >= EGame.GAME_UE4_17 && p + 8 <= b.Length)
                {
                    var nextIdx = BitConverter.ToInt32(b, p);
                    var nextNum = BitConverter.ToInt32(b, p + 4);
                    if (!(nextNum == 0 && nextIdx >= 0 && nextIdx < names.Count && names[nextIdx].StartsWith("FMaterialUniformExpression", StringComparison.Ordinal)))
                        p += 4;
                }
                expr = new ZeroExpr($"Tex:{texIdx}");
                return true;
            }
            case "FMaterialUniformExpressionTextureProperty":
            {
                // UE 4.19-4.23 serializes a nested FMaterialUniformExpression (TextureParameter/Texture) before Property byte;
                // other versions serialize a direct int32 TextureIndex.
                var texIdx = 0;
                if (p + 8 <= b.Length)
                {
                    var peekIdx = BitConverter.ToInt32(b, p);
                    var peekNum = BitConverter.ToInt32(b, p + 4);
                    if (peekNum == 0 && peekIdx >= 0 && peekIdx < names.Count && names[peekIdx].StartsWith("FMaterialUniformExpression", StringComparison.Ordinal))
                    {
                        if (!TryReadExpr(b, ref p, names, game, scalars, vectors, out var texExpr, depth + 1)) return false;
                        if (texExpr is ZeroExpr ze && ze.Kind.StartsWith("Tex", StringComparison.Ordinal))
                        {
                            var colon = ze.Kind.LastIndexOf(':');
                            if (colon >= 0) int.TryParse(ze.Kind[(colon + 1)..], out texIdx);
                        }
                    }
                    else
                    {
                        texIdx = BitConverter.ToInt32(b, p); p += 4;
                    }
                }
                else
                {
                    texIdx = BitConverter.ToInt32(b, p); p += 4;
                }
                var prop = b[p++];
                expr = new TexPropExpr(texIdx, prop);
                return true;
            }
            case "FMaterialUniformExpressionTime":
            case "FMaterialUniformExpressionRealTime":
            case "FMaterialUniformExpressionDeltaTime":
                expr = new ZeroExpr(type);
                return true;
            default:
                Log.Debug("Legacy UE4 unhandled uniform expr '{Type}' ({Game}) @0x{Pos:X}", type, game, p - 8);
                expr = new ZeroExpr(type);
                return false;
        }
    }
}
