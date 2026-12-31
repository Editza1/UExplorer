using System.Text.Json;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Engine.Font;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Objects.UObject;

namespace UExplorer.Export;

/// <summary>Font (UFont composite font) and FontFace (UFontFace / .ufont TTF/OTF/TTC) export for UE5 import.</summary>
public static partial class UnrealBridgeExporter
{
    private static ExportOutcome ExportFontAsset(UFont font, IFileProvider? provider, Action<string>? log)
    {
        var outDir = PrepareExportDir("Font", SanitizeName(font.Name));
        var faces = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        var json = WriteFontFiles(font, provider, outDir, faces, log);
        var manifestPath = WriteManifestAndQueue("Font", font.Name, GetPakPackagePath(font), outDir,
            new Dictionary<string, string> { ["FontJson"] = json });
        log?.Invoke($"[Export to Unreal] Exported Font '{font.Name}' ({faces.Count} font faces) -> {outDir}");
        return new ExportOutcome(true, "Font", font.Name, outDir, manifestPath, $"Exported Font '{font.Name}' ({faces.Count} font faces)");
    }

    private static ExportOutcome ExportFontFaceAsset(UFontFace face, IFileProvider? provider, Action<string>? log)
    {
        var outDir = PrepareExportDir("FontFace", SanitizeName(face.Name));
        var json = WriteFontFaceFiles(face, provider, outDir, log);
        if (string.IsNullOrEmpty(json))
            return new ExportOutcome(false, "FontFace", face.Name, outDir, "", $"Could not extract raw font bytes for '{face.Name}'.");
        var manifestPath = WriteManifestAndQueue("FontFace", face.Name, GetPakPackagePath(face), outDir,
            new Dictionary<string, string> { ["FontFaceJson"] = json });
        log?.Invoke($"[Export to Unreal] Exported FontFace '{face.Name}' -> {outDir}");
        return new ExportOutcome(true, "FontFace", face.Name, outDir, manifestPath, $"Exported FontFace '{face.Name}'");
    }

    private static string? DetectFontExtension(ReadOnlySpan<byte> bytes, int offset = 0)
    {
        if (bytes.Length < offset + 4) return null;
        var b0 = bytes[offset];
        var b1 = bytes[offset + 1];
        var b2 = bytes[offset + 2];
        var b3 = bytes[offset + 3];
        if (b0 == 0x00 && b1 == 0x01 && b2 == 0x00 && b3 == 0x00) return ".ttf";
        if (b0 == (byte)'t' && b1 == (byte)'r' && b2 == (byte)'u' && b3 == (byte)'e') return ".ttf";
        if (b0 == (byte)'O' && b1 == (byte)'T' && b2 == (byte)'T' && b3 == (byte)'O') return ".otf";
        if (b0 == (byte)'t' && b1 == (byte)'t' && b2 == (byte)'c' && b3 == (byte)'f') return ".ttc";
        return null;
    }

    private static (byte[] Data, string Ext)? NormalizeFontBytes(byte[] raw)
    {
        if (raw is null || raw.Length < 4) return null;
        if (DetectFontExtension(raw) is { } directExt)
            return (raw, directExt);

        // UE5+ cooked .ufont files store FFontFaceData::Serialize(): int32 DataLen, byte[DataLen], optional preprocessed SDF geometry.
        if (raw.Length >= 8)
        {
            var len = BitConverter.ToInt32(raw, 0);
            if (len > 4 && 4L + len <= raw.Length && DetectFontExtension(raw, 4) is { } innerExt)
            {
                var slice = new byte[len];
                Buffer.BlockCopy(raw, 4, slice, 0, len);
                return (slice, innerExt);
            }
        }
        return null;
    }

    private static (byte[] Data, string Ext)? ExtractFontFaceBytes(UFontFace face, IFileProvider? provider)
    {
        if (face.FontFaceData?.Data is { Length: > 0 } inlineBytes)
        {
            if (NormalizeFontBytes(inlineBytes) is { } norm)
                return norm;
        }

        if (provider is null) return null;

        var candidates = new List<string>();
        var src = face.GetOrDefault<string>("SourceFilename");
        if (!string.IsNullOrWhiteSpace(src))
        {
            var clean = src.Replace('\\', '/');
            while (clean.StartsWith("../", StringComparison.Ordinal))
                clean = clean[3..];
            candidates.Add(clean);
            if (clean.StartsWith("Engine/", StringComparison.OrdinalIgnoreCase))
                candidates.Add(clean);
        }

        var pkgPath = GetPakPackagePath(face).Replace('\\', '/');
        if (!string.IsNullOrWhiteSpace(pkgPath))
        {
            var resolved = ResolvePakPackagePath(provider, pkgPath, string.Empty).Replace('\\', '/');
            if (!string.IsNullOrWhiteSpace(resolved))
            {
                if (resolved.EndsWith(".uasset", StringComparison.OrdinalIgnoreCase))
                    resolved = Path.ChangeExtension(resolved, null)!.Replace('\\', '/');
                candidates.Add(resolved + ".ufont");
            }
            if (!pkgPath.StartsWith('/'))
                candidates.Add(pkgPath + ".ufont");
        }

        foreach (var cand in candidates.Distinct(StringComparer.OrdinalIgnoreCase))
        {
            if (provider.TrySaveAsset(cand, out var saved) && saved is { Length: > 0 } && NormalizeFontBytes(saved) is { } norm)
                return norm;
        }

        var suffix = "/" + face.Name + ".ufont";
        var match = provider.Files.Keys.FirstOrDefault(k => k.EndsWith(suffix, StringComparison.OrdinalIgnoreCase));
        if (match is not null && provider.TrySaveAsset(match, out var fallbackBytes) && fallbackBytes is { Length: > 0 } &&
            NormalizeFontBytes(fallbackBytes) is { } fallbackNorm)
            return fallbackNorm;

        return null;
    }

    private static string? WriteFontFaceFiles(UFontFace face, IFileProvider? provider, string outDir, Action<string>? log)
    {
        var extracted = ExtractFontFaceBytes(face, provider);
        if (extracted is null)
        {
            log?.Invoke($"[Export to Unreal] Could not locate raw TTF/OTF/TTC data for FontFace '{face.Name}'.");
            return null;
        }

        Directory.CreateDirectory(outDir);
        var fontFilePath = Path.Combine(outDir, SanitizeName(face.Name) + extracted.Value.Ext);
        File.WriteAllBytes(fontFilePath, extracted.Value.Data);

        var payload = new Dictionary<string, object?>
        {
            ["Name"] = face.Name,
            ["PackagePath"] = GetPakPackagePath(face),
            ["FontFile"] = fontFilePath,
            ["Hinting"] = face.GetOrDefault("Hinting", EFontHinting.Default).ToString(),
            ["LoadingPolicy"] = face.GetOrDefault("LoadingPolicy", EFontLoadingPolicy.LazyLoad).ToString(),
            ["LayoutMethod"] = face.GetOrDefault("LayoutMethod", "Metrics")?.ToString(),
            ["bIsAscendOverridden"] = face.GetOrDefault("bIsAscendOverridden", false),
            ["AscendOverriddenValue"] = face.GetOrDefault("AscendOverriddenValue", 0),
            ["bIsDescendOverridden"] = face.GetOrDefault("bIsDescendOverridden", false),
            ["DescendOverriddenValue"] = face.GetOrDefault("DescendOverriddenValue", 0),
            ["StrikeBrushHeightPercentage"] = face.GetOrDefault("StrikeBrushHeightPercentage", 60),
        };

        var jsonPath = Path.Combine(outDir, "font_face.json");
        File.WriteAllText(jsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        return jsonPath;
    }

    private static List<Dictionary<string, object?>> ConvertTypefaceEntries(
        FStructFallback? typeface, IFileProvider? provider, string facesRootDir, Dictionary<string, string> exportedFaces, Action<string>? log)
    {
        var result = new List<Dictionary<string, object?>>();
        var entries = typeface?.GetOrDefault<FStructFallback[]>("Fonts");
        if (entries is null || entries.Length == 0) return result;

        foreach (var entry in entries)
        {
            var entryName = entry.GetOrDefault<FName>("Name").Text;
            var fontData = entry.GetOrDefault<FFontData?>("Font");
            if (fontData is null) continue;

            string? faceRefPath = null;
            var faceIdx = fontData.LocalFontFaceAsset;
            if (faceIdx is { IsNull: false } && faceIdx.ResolvedObject is { } ro)
            {
                faceRefPath = $"{ro.Package.Name}.{ro.Name.Text}";
                if (!exportedFaces.ContainsKey(faceRefPath))
                {
                    try
                    {
                        UFontFace? face = faceIdx.Load() as UFontFace;
                        if (face is null && provider is not null)
                            face = LoadPackageObjectResolved(provider, faceRefPath) as UFontFace;
                        if (face is not null)
                        {
                            var faceDir = Path.Combine(facesRootDir, SanitizeName(face.Name));
                            if (WriteFontFaceFiles(face, provider, faceDir, log) is { } faceJson)
                                exportedFaces[faceRefPath] = faceJson;
                        }
                    }
                    catch (Exception e)
                    {
                        log?.Invoke($"[Export to Unreal] Could not export FontFace '{faceRefPath}': {e.Message}");
                    }
                }
            }

            result.Add(new Dictionary<string, object?>
            {
                ["Name"] = entryName,
                ["FontFace"] = faceRefPath,
                ["Hinting"] = fontData.Hinting.ToString(),
                ["LoadingPolicy"] = fontData.LoadingPolicy.ToString(),
                ["SubFaceIndex"] = fontData.SubFaceIndex
            });
        }
        return result;
    }

    private static string WriteFontFiles(UFont font, IFileProvider? provider, string outDir, Dictionary<string, string> exportedFaces, Action<string>? log)
    {
        Directory.CreateDirectory(outDir);
        var facesRootDir = Path.Combine(Path.GetDirectoryName(outDir) is { } parent && Path.GetFileName(parent).Equals("Fonts", StringComparison.OrdinalIgnoreCase)
            ? Path.GetDirectoryName(parent) ?? outDir
            : outDir, "FontFaces");

        var composite = font.GetOrDefault<FStructFallback?>("CompositeFont");
        var defaultFonts = ConvertTypefaceEntries(composite?.GetOrDefault<FStructFallback?>("DefaultTypeface"), provider, facesRootDir, exportedFaces, log);

        Dictionary<string, object?>? fallbackObj = null;
        if (composite?.GetOrDefault<FStructFallback?>("FallbackTypeface") is { } fb)
        {
            var fbFonts = ConvertTypefaceEntries(fb.GetOrDefault<FStructFallback?>("Typeface"), provider, facesRootDir, exportedFaces, log);
            if (fbFonts.Count > 0)
            {
                fallbackObj = new Dictionary<string, object?>
                {
                    ["ScalingFactor"] = fb.GetOrDefault("ScalingFactor", 1.0f),
                    ["Fonts"] = fbFonts
                };
            }
        }

        var subTypefaces = new List<Dictionary<string, object?>>();
        if (composite?.GetOrDefault<FStructFallback[]>("SubTypefaces") is { } subs)
        {
            foreach (var sub in subs)
            {
                var subFonts = ConvertTypefaceEntries(sub.GetOrDefault<FStructFallback?>("Typeface"), provider, facesRootDir, exportedFaces, log);
                if (subFonts.Count == 0) continue;
                var ranges = sub.Properties.FirstOrDefault(p => p.Name.Text == "CharacterRanges")?.Tag is { } rTag
                    ? PropertyJson.Convert(rTag, 0)
                    : null;
                subTypefaces.Add(new Dictionary<string, object?>
                {
                    ["ScalingFactor"] = sub.GetOrDefault("ScalingFactor", 1.0f),
                    ["Cultures"] = sub.GetOrDefault("Cultures", ""),
                    ["EditorName"] = sub.GetOrDefault<FName>("EditorName").Text,
                    ["CharacterRanges"] = ranges,
                    ["Fonts"] = subFonts
                });
            }
        }

        var payload = new Dictionary<string, object?>
        {
            ["Name"] = font.Name,
            ["PackagePath"] = GetPakPackagePath(font),
            ["FontCacheType"] = font.GetOrDefault("FontCacheType", "Runtime")?.ToString(),
            ["LegacyFontSize"] = font.GetOrDefault("LegacyFontSize", 16),
            ["LegacyFontName"] = font.GetOrDefault<FName>("LegacyFontName").Text,
            ["ScalingFactor"] = font.GetOrDefault("ScalingFactor", 1.0f),
            ["bEnableAscentDescentOverride"] = composite?.GetOrDefault("bEnableAscentDescentOverride", true) ?? true,
            ["DefaultTypeface"] = defaultFonts,
            ["FallbackTypeface"] = fallbackObj,
            ["SubTypefaces"] = subTypefaces,
            ["FontFaces"] = exportedFaces
        };

        var jsonPath = Path.Combine(outDir, "font.json");
        File.WriteAllText(jsonPath, JsonSerializer.Serialize(payload, _jsonOpts));
        return jsonPath;
    }
}
