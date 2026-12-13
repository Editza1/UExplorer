using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Material;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Objects.UObject;
using UExplorer.Rendering;
using UExplorer.Scene;

namespace UExplorer.Export;

/// <summary>
/// Extracts CachedExpressionData.FunctionInfos from cooked UMaterials and pinpoints
/// inlined DXBC shader snippets for custom cooked MaterialFunctions by intersecting
/// 2+ caller materials' shaders (plus shared textures, MPCs, and parameter names).
/// </summary>
public static class MaterialFunctionMiner
{
    public sealed record MinedFunctionData(
        string Name,
        string PackagePath,
        string ObjectPath,
        string Description,
        bool ExposeToLibrary,
        string StateId,
        string Confidence,
        List<string> Callers,
        List<string> SharedTextures,
        List<string> SharedScalarParams,
        List<string> SharedVectorParams,
        List<string> SharedMpcs,
        string PinpointedDxbcAsm,
        string RawMatchedSnippet,
        bool IsVertexStage,
        int PsMaterialCbSlot,
        int PsViewCbSlot,
        Dictionary<string, string> CbSlotParamNames,
        Dictionary<string, float[]> EvaluatedCbSlots,
        Dictionary<string, string> TextureSlotMap);

    /// <summary>
    /// Reads CachedExpressionData.FunctionInfos from a cooked UMaterial (or its parent chain).
    /// Returns deduplicated normalized object paths (e.g. "/Engine/Functions/...", "/Game/.../MF_Foo").
    /// </summary>
    public static List<string> ExtractFunctionInfos(UUnrealMaterial? mat)
    {
        var result = new List<string>();
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        if (mat is null) return result;

        var cached = mat.GetOrDefault<FStructFallback?>("CachedExpressionData");
        var fnInfos = cached?.GetOrDefault<FStructFallback[]>("FunctionInfos");
        if (fnInfos is null || fnInfos.Length == 0) return result;

        foreach (var fi in fnInfos)
        {
            var idx = fi.GetOrDefault<FPackageIndex?>("Function");
            if (idx is null || idx.IsNull) continue;
            string? path = null;
            try
            {
                if (idx.ResolvedObject is { } ro)
                {
                    var outer = ro.Outer?.GetPathName();
                    if (!string.IsNullOrEmpty(outer))
                        path = outer;
                    else
                        path = ro.GetPathName();
                }
            }
            catch { }

            if (string.IsNullOrWhiteSpace(path)) continue;
            // Strip ".AssetName" or ".0" suffix so it's a clean UE package path
            int dotIdx = path.IndexOf('.');
            if (dotIdx > 0) path = path.Substring(0, dotIdx);
            if (seen.Add(path))
                result.Add(path);
        }
        return result;
    }

    /// <summary>
    /// Resolves a UE package path like "/Game/Athena/Environments/Nexus/Materials/MF_NexCoreGlowSimple"
    /// or "/MoleGame/HUD/..." to a mounted pak .uasset path if it exists.
    /// </summary>
    public static string? ResolveUePathToPakPath(IFileProvider provider, string uePath)
    {
        if (string.IsNullOrWhiteSpace(uePath) || uePath.StartsWith("/Engine/", StringComparison.OrdinalIgnoreCase))
            return null;

        string clean = uePath.TrimStart('/');
        if (clean.StartsWith("Game/", StringComparison.OrdinalIgnoreCase))
        {
            string candidate = "FortniteGame/Content/" + clean.Substring("Game/".Length) + ".uasset";
            if (provider.Files.ContainsKey(candidate)) return candidate;
            // Case-insensitive fallback
            var match = provider.Files.Keys.FirstOrDefault(k => k.Equals(candidate, StringComparison.OrdinalIgnoreCase));
            if (match is not null) return match;
        }
        else
        {
            // GameFeature / plugin mount: "/MoleGame/Foo/Bar" -> ".../MoleGame/Content/Foo/Bar.uasset"
            int slash = clean.IndexOf('/');
            if (slash > 0)
            {
                string root = clean.Substring(0, slash);
                string rest = clean.Substring(slash + 1) + ".uasset";
                string suffix = $"/{root}/Content/{rest}";
                var match = provider.Files.Keys.FirstOrDefault(k => k.EndsWith(suffix, StringComparison.OrdinalIgnoreCase));
                if (match is not null) return match;
            }
        }
        return null;
    }

    /// <summary>
    /// Fast tiered locality search for 2+ UMaterial callers that reference targetFuncName / targetStateId.
    /// </summary>
    public static List<string> FindCallers(IFileProvider provider, string mfPakPath, string mfName, string stateId, int maxCallers = 3)
    {
        var callers = new List<string>();
        var visited = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        string dir = Path.GetDirectoryName(mfPakPath)?.Replace('\\', '/') ?? "";
        string parentDir = Path.GetDirectoryName(dir)?.Replace('\\', '/') ?? "";
        string grandParentDir = Path.GetDirectoryName(parentDir)?.Replace('\\', '/') ?? "";

        // Build tiered candidate lists: same folder -> parent -> grandparent -> same GameFeature/area
        var tiers = new List<string>();
        if (!string.IsNullOrEmpty(dir)) tiers.Add(dir + "/");
        if (!string.IsNullOrEmpty(parentDir) && parentDir != dir) tiers.Add(parentDir + "/");
        if (!string.IsNullOrEmpty(grandParentDir) && grandParentDir != parentDir) tiers.Add(grandParentDir + "/");

        // Also add a broader plugin/area prefix if needed
        var parts = mfPakPath.Split('/');
        if (parts.Length >= 5 && parts[1].Equals("Plugins", StringComparison.OrdinalIgnoreCase))
        {
            tiers.Add(string.Join("/", parts.Take(5)) + "/");
        }
        else if (parts.Length >= 4)
        {
            tiers.Add(string.Join("/", parts.Take(4)) + "/");
        }

        int scannedPackages = 0;
        const int MaxScanBudget = 180;

        foreach (var prefix in tiers)
        {
            if (callers.Count >= maxCallers || scannedPackages >= MaxScanBudget) break;

            var candidates = provider.Files.Keys
                .Where(k => k.StartsWith(prefix, StringComparison.OrdinalIgnoreCase) &&
                            k.EndsWith(".uasset", StringComparison.OrdinalIgnoreCase) &&
                            !k.Equals(mfPakPath, StringComparison.OrdinalIgnoreCase))
                .Where(k =>
                {
                    var fn = Path.GetFileNameWithoutExtension(k);
                    // Prioritize master materials (M_*, Mat_*, not MI_* / T_* / SM_*)
                    return fn.StartsWith("M_", StringComparison.OrdinalIgnoreCase) ||
                           fn.StartsWith("Mat_", StringComparison.OrdinalIgnoreCase) ||
                           fn.StartsWith("MM_", StringComparison.OrdinalIgnoreCase) ||
                           (k.Contains("/Materials/", StringComparison.OrdinalIgnoreCase) &&
                            !fn.StartsWith("MI_", StringComparison.OrdinalIgnoreCase) &&
                            !fn.StartsWith("MF_", StringComparison.OrdinalIgnoreCase) &&
                            !fn.StartsWith("T_", StringComparison.OrdinalIgnoreCase) &&
                            !fn.EndsWith("_Inst", StringComparison.OrdinalIgnoreCase));
                })
                .Take(MaxScanBudget - scannedPackages)
                .ToList();

            foreach (var cand in candidates)
            {
                if (!visited.Add(cand)) continue;
                if (callers.Count >= maxCallers || scannedPackages >= MaxScanBudget) break;
                scannedPackages++;

                try
                {
                    if (!provider.TryLoadPackage(cand, out var pkg)) continue;
                    var mat = pkg.GetExports().OfType<UMaterial>().FirstOrDefault();
                    if (mat is null) continue;

                    var cached = mat.GetOrDefault<FStructFallback?>("CachedExpressionData");
                    var fnInfos = cached?.GetOrDefault<FStructFallback[]>("FunctionInfos");
                    if (fnInfos is null || fnInfos.Length == 0) continue;

                    bool matches = false;
                    foreach (var fi in fnInfos)
                    {
                        var fiState = fi.GetOrDefault<FGuid>("StateId").ToString();
                        if (!string.IsNullOrEmpty(stateId) && fiState.Equals(stateId, StringComparison.OrdinalIgnoreCase))
                        {
                            matches = true;
                            break;
                        }
                        var idx = fi.GetOrDefault<FPackageIndex?>("Function");
                        if (idx?.ResolvedObject?.Name.Text.Equals(mfName, StringComparison.OrdinalIgnoreCase) == true)
                        {
                            matches = true;
                            break;
                        }
                    }

                    if (matches)
                    {
                        callers.Add(cand);
                    }
                }
                catch { }
            }
        }

        return callers;
    }

    private sealed record DxbcLine(string Sig, string Raw, string Op);

    private static bool IsBoilerplateLine(string raw)
    {
        // Strip UE BasePass / Velocity / GBuffer / BoundsCheck / Fog / Slate epilogue boilerplate
        return raw.Contains("cb0[44]") || raw.Contains("cb0[45]") || raw.Contains("cb0[46]") || raw.Contains("cb0[47]") ||
               raw.Contains("cb0[65]") || raw.Contains("cb0[126]") || raw.Contains("cb0[129]") || raw.Contains("cb0[130]") ||
               raw.Contains("cb0[132]") || raw.Contains("cb0[133]") || raw.Contains("cb0[135]") || raw.Contains("cb0[136]") ||
               raw.Contains("cb0[137]") || raw.Contains("cb0[138]") || raw.Contains("cb0[139]") || raw.Contains("cb0[140]") ||
               raw.Contains("cb0[145]") || raw.Contains("cb0[154]") || raw.Contains("cb0[183]") || raw.Contains("cb0[208]") ||
               raw.Contains("cb0[209]") || raw.Contains("0.249500") || raw.Contains("0.499992") || raw.Contains("0.000015") ||
               raw.Contains("0.000002") || raw.Contains("0.577000") || raw.Contains("2.040400") || raw.Contains("-4.795100") ||
               raw.Contains("2.755200") || raw.Contains("0.003131") || raw.Contains("12.920000") || raw.Contains("0.416667") ||
               raw.Contains("o1.") || raw.Contains("o2.") || raw.Contains("o3.") || raw.Contains("o4.") ||
               raw.StartsWith("ret", StringComparison.OrdinalIgnoreCase) ||
               raw.StartsWith("else", StringComparison.OrdinalIgnoreCase) ||
               raw.StartsWith("endif", StringComparison.OrdinalIgnoreCase);
    }

    private static List<DxbcLine> ParseDxbcBody(string asm)
    {
        var list = new List<DxbcLine>();
        if (string.IsNullOrWhiteSpace(asm)) return list;
        foreach (var line in asm.Split('\n'))
        {
            var t = line.Trim();
            if (string.IsNullOrEmpty(t) || t.StartsWith("//") || t.StartsWith("dcl_") ||
                t.StartsWith("ps_") || t.StartsWith("vs_"))
                continue;
            var parts = t.Split(' ', StringSplitOptions.RemoveEmptyEntries);
            if (parts.Length == 0) continue;
            string op = parts[0];
            string sig = op;
            var lm = Regex.Match(t, @"l\(([^)]+)\)");
            if (lm.Success)
            {
                // Pick the first non-zero float literal in l(...) so SIMD lane packing matches scalar
                var nums = lm.Groups[1].Value.Split(',');
                float chosen = 0f;
                bool hasNum = false;
                foreach (var n in nums)
                {
                    if (float.TryParse(n.Trim(), NumberStyles.Float, CultureInfo.InvariantCulture, out float fv))
                    {
                        if (!hasNum || (Math.Abs(chosen) < 1e-6f && Math.Abs(fv) >= 1e-6f))
                        {
                            chosen = fv;
                            hasNum = true;
                        }
                    }
                }
                if (hasNum)
                    sig += $"({chosen:0.###})";
            }
            list.Add(new DxbcLine(sig, t, op));
        }
        return list;
    }

    /// <summary>
    /// Extracts ALL non-overlapping shared non-boilerplate DXBC blocks (>=4 insts each, with up to 2-inst FXC interleaving tolerance)
    /// between caller 0 and caller 1, preserving original execution order so large multi-stage MaterialFunctions aren't truncated.
    /// </summary>
    private static List<string> IntersectDxbcBlocks(string asmA, string asmB)
    {
        var a = ParseDxbcBody(asmA);
        var b = ParseDxbcBody(asmB);
        if (a.Count == 0 || b.Count == 0) return [];

        var bIndex = new Dictionary<string, List<int>>(StringComparer.Ordinal);
        for (int j = 0; j < b.Count; j++)
        {
            if (IsBoilerplateLine(b[j].Raw)) continue;
            if (!bIndex.TryGetValue(b[j].Sig, out var pos)) bIndex[b[j].Sig] = pos = new List<int>();
            pos.Add(j);
        }

        var merged = new List<string>();
        int i = 0;
        while (i < a.Count)
        {
            if (IsBoilerplateLine(a[i].Raw) || !bIndex.TryGetValue(a[i].Sig, out var starts))
            {
                i++;
                continue;
            }

            List<string>? bestRun = null;
            int bestEndA = i + 1;

            foreach (int sj in starts)
            {
                var cur = new List<string> { a[i].Raw };
                int ai = i + 1;
                int bj = sj + 1;
                while (ai < a.Count && bj < b.Count)
                {
                    if (IsBoilerplateLine(a[ai].Raw)) break;
                    if (a[ai].Sig == b[bj].Sig && !IsBoilerplateLine(b[bj].Raw))
                    {
                        cur.Add(a[ai].Raw);
                        ai++; bj++;
                    }
                    else
                    {
                        // Allow up to 2 interleaved FXC instructions in either A or B
                        bool advanced = false;
                        for (int gapB = 1; gapB <= 2 && bj + gapB < b.Count && !advanced; gapB++)
                        {
                            if (a[ai].Sig == b[bj + gapB].Sig && !IsBoilerplateLine(b[bj + gapB].Raw))
                            {
                                cur.Add(a[ai].Raw);
                                ai++; bj += gapB + 1;
                                advanced = true;
                            }
                        }
                        for (int gapA = 1; gapA <= 2 && ai + gapA < a.Count && !advanced; gapA++)
                        {
                            if (!IsBoilerplateLine(a[ai + gapA].Raw) && !IsBoilerplateLine(b[bj].Raw) && a[ai + gapA].Sig == b[bj].Sig)
                            {
                                cur.Add(a[ai + gapA].Raw);
                                ai += gapA + 1; bj++;
                                advanced = true;
                            }
                        }
                        if (!advanced) break;
                    }
                }
                if (bestRun is null || cur.Count > bestRun.Count)
                {
                    bestRun = cur;
                    bestEndA = ai;
                }
            }

            if (bestRun is { Count: >= 4 })
            {
                merged.AddRange(bestRun);
                i = bestEndA;
            }
            else
            {
                i++;
            }
        }

        return merged;
    }

    private static string BuildSyntheticDxbc(string originalAsm, List<string> matchedLines)
    {
        if (matchedLines.Count == 0) return string.Empty;
        var sb = new StringBuilder();

        // Copy input signature & dcl_* declarations from caller 0 so UExplorerShaderTranslator has exact register/CB/texture metadata
        foreach (var line in originalAsm.Split('\n'))
        {
            var t = line.TrimEnd('\r');
            var tr = t.Trim();
            if (tr.StartsWith("//") || tr.StartsWith("ps_") || tr.StartsWith("vs_") || tr.StartsWith("dcl_"))
            {
                sb.AppendLine(t);
            }
            else if (sb.Length > 0 && !string.IsNullOrEmpty(tr))
            {
                break;
            }
        }

        // Emit matched instructions
        string lastDst = "";
        foreach (var ml in matchedLines)
        {
            sb.AppendLine(ml);
            var m = Regex.Match(ml, @"^\S+\s+(r\d+(?:\.[xyzw]+)?)");
            if (m.Success) lastDst = m.Groups[1].Value;
        }

        // Wire the last written temp register to o0 so the translator's root collector captures it as the FunctionOutput!
        if (!string.IsNullOrEmpty(lastDst))
        {
            if (lastDst.Contains('.'))
            {
                string mask = lastDst.Substring(lastDst.IndexOf('.') + 1);
                if (mask.Length == 1)
                    sb.AppendLine($"mov o0.xyz, {lastDst.Substring(0, lastDst.IndexOf('.'))}.{mask}{mask}{mask}{mask}");
                else if (mask.Length == 2)
                    sb.AppendLine($"mov o0.xy, {lastDst}");
                else
                    sb.AppendLine($"mov o0.xyz, {lastDst}");
            }
            else
            {
                sb.AppendLine($"mov o0.xyz, {lastDst}.xyzx");
            }
        }
        sb.AppendLine("ret");
        return sb.ToString();
    }

    public static MinedFunctionData Mine(IFileProvider provider, UObject mfObj, string mfPakPath, Action<string>? log = null)
    {
        string name = mfObj.Name;
        string desc = mfObj.GetOrDefault<string>("Description") ?? "";
        bool expose = mfObj.GetOrDefault<bool>("bExposeToLibrary");
        string stateId = mfObj.GetOrDefault<FGuid>("StateId").ToString();
        string objPath = mfObj.GetPathName();
        int dot = objPath.IndexOf('.');
        if (dot > 0) objPath = objPath.Substring(0, dot);

        var callers = FindCallers(provider, mfPakPath, name, stateId, maxCallers: 3);
        log?.Invoke($"[MaterialFunction] '{name}': found {callers.Count} caller material(s): {string.Join(", ", callers.Select(Path.GetFileNameWithoutExtension))}");

        var sharedTextures = new List<string>();
        var sharedScalars = new List<string>();
        var sharedVectors = new List<string>();
        var sharedMpcs = new List<string>();
        string syntheticAsm = "";
        string rawMatched = "";
        bool isVs = name.Contains("WPO", StringComparison.OrdinalIgnoreCase);
        int psMatCb = -1, psViewCb = -1;
        var cbSlotNames = new Dictionary<string, string>();
        var evalSlots = new Dictionary<string, float[]>();
        var texSlots = new Dictionary<string, string>();
        string confidence = "SingleCallerStub";

        if (callers.Count >= 2)
        {
            try
            {
                var matAssets = new List<(MaterialAsset Asset, string PsAsm, string VsAsm, List<string> Texs, List<string> Mpcs, List<string> Scalars, List<string> Vectors)>();
                foreach (var cp in callers.Take(2))
                {
                    if (!provider.TryLoadPackage(cp, out var pkg)) continue;
                    var umat = pkg.GetExports().OfType<UMaterial>().FirstOrDefault();
                    if (umat is null) continue;
                    var ma = new MaterialAsset(umat);
                    string psAsm = "", vsAsm = "";
                    var scalars = new List<string>();
                    var vectors = new List<string>();
                    var shaderSets = ma.GetNativeShaders(validateOnDevice: false);
                    var primarySet = shaderSets.FirstOrDefault(s => s.Shaders.Any(sh => sh.Bytecode.Length > 0));
                    if (primarySet is not null)
                    {
                        var ps = primarySet.Shaders.FirstOrDefault(s => s.ShaderType.Contains("TBasePassPS", StringComparison.OrdinalIgnoreCase) && s.Bytecode.Length > 0)
                                 ?? primarySet.Shaders.FirstOrDefault(s => s.ShaderType.Contains("PS", StringComparison.Ordinal) && s.Bytecode.Length > 0);
                        var vs = primarySet.Shaders.FirstOrDefault(s => s.ShaderType.Contains("TBasePassVS", StringComparison.OrdinalIgnoreCase) && s.Bytecode.Length > 0)
                                 ?? primarySet.Shaders.FirstOrDefault(s => s.ShaderType.Contains("VS", StringComparison.Ordinal) && s.Bytecode.Length > 0);
                        if (ps is not null)
                            psAsm = ps.Disassembly ??= D3D11NativeShaderDevice.Disassemble(ps) ?? "";
                        if (vs is not null)
                            vsAsm = vs.Disassembly ??= D3D11NativeShaderDevice.Disassemble(vs) ?? "";
                        if (primarySet.UniformSet is { } us)
                        {
                            foreach (var sp in us.UniformScalarParameters ?? [])
                            {
                                var pn = sp.ParameterInfo?.Name.Text ?? sp.ParameterName;
                                if (!string.IsNullOrWhiteSpace(pn) && pn != "None") scalars.Add(pn);
                            }
                            foreach (var vp in us.UniformVectorParameters ?? [])
                            {
                                var pn = vp.ParameterInfo?.Name.Text ?? vp.ParameterName;
                                if (!string.IsNullOrWhiteSpace(pn) && pn != "None") vectors.Add(pn);
                            }
                        }
                    }

                    var cached = umat.GetOrDefault<FStructFallback?>("CachedExpressionData");
                    var texList = new List<string>();
                    foreach (var t in cached?.GetOrDefault<FPackageIndex[]>("ReferencedTextures") ?? [])
                        if (t?.ResolvedObject?.Name.Text is { Length: > 0 } tn) texList.Add(tn);
                    var mpcList = new List<string>();
                    foreach (var m in cached?.GetOrDefault<FStructFallback[]>("ParameterCollectionInfos") ?? [])
                        if (m.GetOrDefault<FPackageIndex?>("ParameterCollection")?.ResolvedObject?.Name.Text is { Length: > 0 } mn) mpcList.Add(mn);

                    matAssets.Add((ma, psAsm, vsAsm, texList.Distinct().ToList(), mpcList.Distinct().ToList(), scalars.Distinct().ToList(), vectors.Distinct().ToList()));
                }

                if (matAssets.Count >= 2)
                {
                    sharedTextures = matAssets[0].Texs.Intersect(matAssets[1].Texs, StringComparer.OrdinalIgnoreCase).ToList();
                    sharedMpcs = matAssets[0].Mpcs.Intersect(matAssets[1].Mpcs, StringComparer.OrdinalIgnoreCase).ToList();
                    sharedScalars = matAssets[0].Scalars.Intersect(matAssets[1].Scalars, StringComparer.OrdinalIgnoreCase).ToList();
                    sharedVectors = matAssets[0].Vectors.Intersect(matAssets[1].Vectors, StringComparer.OrdinalIgnoreCase).ToList();

                    string asmA = isVs ? matAssets[0].VsAsm : matAssets[0].PsAsm;
                    string asmB = isVs ? matAssets[1].VsAsm : matAssets[1].PsAsm;
                    var matched = IntersectDxbcBlocks(asmA, asmB);
                    if (matched.Count == 0 && !isVs && !string.IsNullOrEmpty(matAssets[0].VsAsm) && !string.IsNullOrEmpty(matAssets[1].VsAsm))
                    {
                        matched = IntersectDxbcBlocks(matAssets[0].VsAsm, matAssets[1].VsAsm);
                        if (matched.Count > 0)
                        {
                            isVs = true;
                            asmA = matAssets[0].VsAsm;
                        }
                    }

                    if (matched.Count > 0)
                    {
                        confidence = "ExactMultiCaller";
                        rawMatched = string.Join("\n", matched);
                        syntheticAsm = BuildSyntheticDxbc(asmA, matched);
                        log?.Invoke($"[MaterialFunction] Pinpointed {matched.Count} shared DXBC instructions for '{name}' (stage={(isVs ? "VS" : "PS")})");
                    }
                    else
                    {
                        confidence = "MultiCallerNoContiguousMatch";
                    }
                }
            }
            catch (Exception ex)
            {
                log?.Invoke($"[MaterialFunction] Mining warning for '{name}': {ex.Message}");
            }
        }

        return new MinedFunctionData(
            Name: name,
            PackagePath: mfPakPath,
            ObjectPath: objPath,
            Description: desc,
            ExposeToLibrary: expose,
            StateId: stateId,
            Confidence: confidence,
            Callers: callers,
            SharedTextures: sharedTextures,
            SharedScalarParams: sharedScalars,
            SharedVectorParams: sharedVectors,
            SharedMpcs: sharedMpcs,
            PinpointedDxbcAsm: syntheticAsm,
            RawMatchedSnippet: rawMatched,
            IsVertexStage: isVs,
            PsMaterialCbSlot: psMatCb,
            PsViewCbSlot: psViewCb,
            CbSlotParamNames: cbSlotNames,
            EvaluatedCbSlots: evalSlots,
            TextureSlotMap: texSlots);
    }
}
