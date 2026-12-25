using System.Text.Json;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Material;
using CUE4Parse.UE4.Assets.Exports.StaticMesh;
using CUE4Parse.UE4.Assets.Exports.Texture;
using UExplorer.Scene;

namespace UExplorer.Export;

/// <summary>Level Sequence and Widget Blueprint export (generic property dumps the UE5 plugin rebuilds).</summary>
public static partial class UnrealBridgeExporter
{
    private static readonly HashSet<string> SequenceSkipProps = new(StringComparer.Ordinal)
    {
        "EvaluationField", "EntityComponentField", "CompiledData", "EvaluationTemplate", "SequenceSignature", "Signature",
        "SequenceIdToEditorOnlyData", "Hierarchy", "TemplateStore"
    };

    private sealed class ReferencedAssets
    {
        public readonly Dictionary<string, string> Meshes = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> Materials = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> Textures = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> TextureJsons = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> TexturePackagePaths = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> Curves = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> Fonts = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> FontFaces = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> SubSequences = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> Widgets = new(StringComparer.OrdinalIgnoreCase);
    }

    private static readonly HashSet<string> CommonStylePropKeys = new(StringComparer.OrdinalIgnoreCase)
    {
        "Style", "NormalTextStyle", "SelectedTextStyle", "DisabledTextStyle", "HoveredTextStyle",
        "NormalHoveredTextStyle", "SelectedHoveredTextStyle", "NormalDisabledTextStyle", "SelectedDisabledTextStyle"
    };

    private static bool IsCommonStyleRef(string? parentKey, string path, string cls)
    {
        if (cls != "BlueprintGeneratedClass")
            return false;
        if (parentKey is not null && CommonStylePropKeys.Contains(parentKey))
            return true;
        return path.Contains("TextStyle", StringComparison.OrdinalIgnoreCase) ||
               path.Contains("BorderStyle", StringComparison.OrdinalIgnoreCase) ||
               path.Contains("ButtonStyle", StringComparison.OrdinalIgnoreCase) ||
               path.Contains("/Border/Border", StringComparison.OrdinalIgnoreCase) ||
               path.Contains("/Button/", StringComparison.OrdinalIgnoreCase);
    }

    private static void DeepMergeStyleDict(Dictionary<string, object?> dst, Dictionary<string, object?> src)
    {
        foreach (var (key, val) in src)
        {
            if (val is Dictionary<string, object?> srcDict &&
                !srcDict.ContainsKey("$ref") &&
                dst.TryGetValue(key, out var existing) &&
                existing is Dictionary<string, object?> dstDict &&
                !dstDict.ContainsKey("$ref"))
            {
                DeepMergeStyleDict(dstDict, srcDict);
            }
            else if (val is Dictionary<string, object?> srcCopy)
            {
                var clone = new Dictionary<string, object?>(StringComparer.Ordinal);
                DeepMergeStyleDict(clone, srcCopy);
                dst[key] = clone;
            }
            else
            {
                dst[key] = val;
            }
        }
    }

    private static Dictionary<string, object?>? LoadMergedStyleProps(IFileProvider provider, string path, bool allowAnyBlueprint)
    {
        var chain = new List<Dictionary<string, object?>>();
        var visited = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var currentPath = path;
        string? rootNativeName = null;

        for (var depth = 0; depth < 16 && !string.IsNullOrWhiteSpace(currentPath); depth++)
        {
            var clean = currentPath.Replace('\\', '/');
            var lastSlash = clean.LastIndexOf('/');
            var dotIdx = clean.LastIndexOf('.');
            var pkgPart = dotIdx > lastSlash ? clean[..dotIdx] : clean;
            var className = dotIdx > lastSlash ? clean[(dotIdx + 1)..] : "";

            if (pkgPart.StartsWith("/Script/", StringComparison.OrdinalIgnoreCase) || !visited.Add(pkgPart))
                break;

            var resolved = ResolvePakPackagePath(provider, pkgPart, string.Empty);
            if (resolved.EndsWith(".uasset", StringComparison.OrdinalIgnoreCase))
                resolved = Path.ChangeExtension(resolved, null)!.Replace('\\', '/');
            if (string.IsNullOrEmpty(resolved) || !provider.TryLoadPackage(resolved, out var stylePkg))
                break;

            var exports = stylePkg.GetExports().ToList();
            var uclass = exports.OfType<CUE4Parse.UE4.Objects.UObject.UClass>()
                .FirstOrDefault(e => string.IsNullOrEmpty(className) || e.Name.Equals(className, StringComparison.OrdinalIgnoreCase))
                ?? exports.OfType<CUE4Parse.UE4.Objects.UObject.UClass>().FirstOrDefault();

            UObject? cdo = null;
            if (uclass?.ClassDefaultObject is { IsNull: false } cdoIdx)
                cdo = cdoIdx.Load() as UObject;
            cdo ??= exports.FirstOrDefault(e =>
                e.Name.StartsWith("Default__", StringComparison.Ordinal) &&
                (uclass is not null
                    ? e.Name.Equals("Default__" + uclass.Name, StringComparison.OrdinalIgnoreCase)
                    : string.IsNullOrEmpty(className) || e.Name.Contains(className, StringComparison.OrdinalIgnoreCase)));

            if (cdo is not null)
                chain.Add(PropertyJson.Properties(cdo, depth: 1));

            var sup = uclass?.SuperStruct;
            if (sup is not { IsNull: false } || sup.ResolvedObject is null)
                break;

            var supPkg = sup.ResolvedObject.Package?.Name ?? "";
            var supName = sup.ResolvedObject.Name.Text;
            if (supPkg.StartsWith("/Script/", StringComparison.OrdinalIgnoreCase))
            {
                rootNativeName = supName;
                break;
            }
            currentPath = string.IsNullOrEmpty(supPkg) ? "" : $"{supPkg}.{supName}";
        }

        if (!allowAnyBlueprint && rootNativeName is not null &&
            !rootNativeName.Contains("TextStyle", StringComparison.OrdinalIgnoreCase) &&
            !rootNativeName.Contains("BorderStyle", StringComparison.OrdinalIgnoreCase) &&
            !rootNativeName.Contains("ButtonStyle", StringComparison.OrdinalIgnoreCase))
            return null;

        if (chain.Count == 0)
            return null;

        var merged = new Dictionary<string, object?>(StringComparer.Ordinal);
        for (var i = chain.Count - 1; i >= 0; i--)
            DeepMergeStyleDict(merged, chain[i]);
        return merged.Count > 0 ? merged : null;
    }

    /// <summary>Walks a converted JSON tree and exports referenced meshes / materials / textures / sequences / widgets next to it.</summary>
    private static void ExportReferencedAssets(object? node, IFileProvider? provider, string outDir, ReferencedAssets refs,
        HashSet<string> visitedSequences, Action<string>? log, bool followSequences, bool followWidgets, string? parentKey = null)
    {
        switch (node)
        {
            case Dictionary<string, object?> dict:
            {
                if (dict.TryGetValue("$ref", out var r) && r is string path && path != "None" && provider is not null)
                {
                    var cls = dict.TryGetValue("$class", out var c) ? c as string ?? "" : "";
                    TryExportReference(path, cls, provider, outDir, refs, visitedSequences, log, followSequences, followWidgets);
                    if (followWidgets && !dict.ContainsKey("$styleProps") && IsCommonStyleRef(parentKey, path, cls))
                    {
                        try
                        {
                            var byPath = path.Contains("TextStyle", StringComparison.OrdinalIgnoreCase) ||
                                         path.Contains("BorderStyle", StringComparison.OrdinalIgnoreCase) ||
                                         path.Contains("ButtonStyle", StringComparison.OrdinalIgnoreCase) ||
                                         path.Contains("/Border/Border", StringComparison.OrdinalIgnoreCase);
                            if (LoadMergedStyleProps(provider, path, allowAnyBlueprint: byPath) is { } merged)
                                dict["$styleProps"] = merged;
                        }
                        catch { }
                    }
                }
                foreach (var (k, v) in dict)
                    ExportReferencedAssets(v, provider, outDir, refs, visitedSequences, log, followSequences, followWidgets, k);
                break;
            }
            case List<object?> list:
                foreach (var v in list)
                    ExportReferencedAssets(v, provider, outDir, refs, visitedSequences, log, followSequences, followWidgets, parentKey);
                break;
        }
    }

    private static UObject? LoadPackageObjectResolved(IFileProvider provider, string path)
    {
        if (string.IsNullOrWhiteSpace(path) || path == "None")
            return null;
        try
        {
            if (provider.TryLoadPackageObject(path, out var direct) && direct is not null)
                return direct;
        }
        catch { }

        // Resolve GameFeature / plugin virtual mount paths (e.g. /MoleUI/HUD/Materials/X.X -> FortniteGame/Plugins/GameFeatures/Mole/MoleUI/Content/HUD/Materials/X)
        try
        {
            var clean = path.Replace('\\', '/');
            var lastSlash = clean.LastIndexOf('/');
            var dotIdx = clean.LastIndexOf('.');
            var pkgPart = dotIdx > lastSlash ? clean[..dotIdx] : clean;
            var objName = dotIdx > lastSlash ? clean[(dotIdx + 1)..] : null;
            var resolved = ResolvePakPackagePath(provider, pkgPart, string.Empty);
            if (!string.IsNullOrWhiteSpace(resolved))
            {
                if (resolved.EndsWith(".uasset", StringComparison.OrdinalIgnoreCase) ||
                    resolved.EndsWith(".umap", StringComparison.OrdinalIgnoreCase))
                    resolved = Path.ChangeExtension(resolved, null)!.Replace('\\', '/');

                if (!string.IsNullOrEmpty(objName))
                {
                    if (provider.TryLoadPackageObject($"{resolved}.{objName}", out var byFull) && byFull is not null)
                        return byFull;
                }
                if (provider.TryLoadPackage(resolved, out var pkg))
                {
                    var exports = pkg.GetExports().ToList();
                    if (!string.IsNullOrEmpty(objName))
                    {
                        var exact = exports.FirstOrDefault(e => e.Name.Equals(objName, StringComparison.OrdinalIgnoreCase));
                        if (exact is not null) return exact;
                    }
                    return exports.FirstOrDefault();
                }
            }
        }
        catch { }
        return null;
    }

    private static void TryExportReference(string path, string cls, IFileProvider provider, string outDir, ReferencedAssets refs,
        HashSet<string> visitedSequences, Action<string>? log, bool followSequences, bool followWidgets)
    {
        try
        {
            if (cls is "StaticMesh" && !refs.Meshes.ContainsKey(path))
            {
                if (LoadPackageObjectResolved(provider, path) is UStaticMesh sm)
                {
                    var dir = Path.Combine(outDir, "Meshes", SanitizeName(sm.Name));
                    Directory.CreateDirectory(dir);
                    refs.Meshes[path] = WriteStaticMeshFiles(sm, dir, Path.Combine(outDir, "Materials"), new Dictionary<string, string>());
                }
            }
            else if (cls.StartsWith("Material", StringComparison.Ordinal) && !cls.StartsWith("MaterialParameterCollection", StringComparison.Ordinal) &&
                     !refs.Materials.ContainsKey(path))
            {
                if (LoadPackageObjectResolved(provider, path) is UUnrealMaterial mat)
                {
                    var asset = new MaterialAsset(mat);
                    var dir = Path.Combine(outDir, "Materials", GetUniqueMaterialExportName(asset));
                    Directory.CreateDirectory(dir);
                    refs.Materials[path] = WriteMaterialFiles(asset, dir).MatJsonPath;
                }
            }
            else if (cls is "CurveLinearColorAtlas" && !refs.Curves.ContainsKey(path))
            {
                if (LoadPackageObjectResolved(provider, path) is { } atlas)
                    refs.Curves[path] = WriteCurveAtlasFiles(atlas, Path.Combine(outDir, "Curves", SanitizeName(atlas.Name)));
            }
            else if (cls is "CurveLinearColor" or "CurveFloat" or "CurveVector" && !refs.Curves.ContainsKey(path))
            {
                if (LoadPackageObjectResolved(provider, path) is { } curve)
                    refs.Curves[path] = WriteCurveFiles(curve, Path.Combine(outDir, "Curves", SanitizeName(curve.Name)));
            }
            else if (cls.StartsWith("Texture", StringComparison.Ordinal) && !refs.Textures.ContainsKey(path))
            {
                if (LoadPackageObjectResolved(provider, path) is UTexture tex)
                {
                    var texDir = Path.Combine(outDir, "Textures", SanitizeName(tex.Name));
                    if (WriteTextureFiles(tex, texDir, tex.Name) is { } info)
                    {
                        refs.Textures[path] = info.ImageFile;
                        refs.TextureJsons[path] = info.TextureJsonPath;
                        refs.TexturePackagePaths[path] = GetPakPackagePath(tex);
                    }
                }
            }
            else if (cls is "Font" && !refs.Fonts.ContainsKey(path))
            {
                if (LoadPackageObjectResolved(provider, path) is CUE4Parse.UE4.Assets.Exports.Engine.Font.UFont font)
                    refs.Fonts[path] = WriteFontFiles(font, provider, Path.Combine(outDir, "Fonts", SanitizeName(font.Name)), refs.FontFaces, log);
            }
            else if (cls is "FontFace" && !refs.FontFaces.ContainsKey(path))
            {
                if (LoadPackageObjectResolved(provider, path) is CUE4Parse.UE4.Assets.Exports.Engine.Font.UFontFace face)
                {
                    if (WriteFontFaceFiles(face, provider, Path.Combine(outDir, "FontFaces", SanitizeName(face.Name)), log) is { } faceJson)
                        refs.FontFaces[path] = faceJson;
                }
            }
            else if (followSequences && cls is "LevelSequence" && visitedSequences.Add(path))
            {
                if (LoadPackageObjectResolved(provider, path) is { } seq)
                    refs.SubSequences[path] = WriteLevelSequenceFiles(seq, provider, Path.Combine(outDir, "SubSequences", SanitizeName(seq.Name)), visitedSequences, log);
            }
            else if (followWidgets && cls is "WidgetBlueprintGeneratedClass" && visitedSequences.Add(path))
            {
                if (LoadPackageObjectResolved(provider, path) is { } wbp)
                    refs.Widgets[path] = WriteWidgetFiles(wbp, provider, Path.Combine(outDir, "Widgets", SanitizeName(wbp.Name.TrimEnd('C').TrimEnd('_'))), visitedSequences, log);
            }
        }
        catch (Exception e)
        {
            log?.Invoke($"[Export to Unreal] Could not export referenced {cls} '{path}': {e.Message}");
        }
    }

    // ---------------------------------------------------------------- Level Sequences

    private static ExportOutcome ExportLevelSequence(UObject sequence, IFileProvider? provider, Action<string>? log)
    {
        var outDir = PrepareExportDir("LevelSequence", SanitizeName(sequence.Name));
        var json = WriteLevelSequenceFiles(sequence, provider, outDir, new HashSet<string>(StringComparer.OrdinalIgnoreCase), log);
        var manifestPath = WriteManifestAndQueue("LevelSequence", sequence.Name, GetPakPackagePath(sequence), outDir,
            new Dictionary<string, string> { ["SequenceJson"] = json });
        log?.Invoke($"[Export to Unreal] Exported Level Sequence '{sequence.Name}' -> {outDir}");
        return new ExportOutcome(true, "LevelSequence", sequence.Name, outDir, manifestPath, $"Exported Level Sequence '{sequence.Name}'");
    }

    private static string WriteLevelSequenceFiles(UObject sequence, IFileProvider? provider, string outDir, HashSet<string> visited, Action<string>? log)
    {
        Directory.CreateDirectory(outDir);
        visited.Add($"{sequence.Owner?.Name}.{sequence.Name}");

        object? movieScene = null;
        var msIndex = sequence.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>("MovieScene");
        if (msIndex is { IsNull: false } && msIndex.Load() is UObject ms)
            movieScene = PropertyJson.Properties(ms, depth: 5, skip: SequenceSkipProps);

        var sequenceProps = PropertyJson.Properties(sequence, depth: 1, skip: new HashSet<string>(SequenceSkipProps) { "MovieScene" });

        var refs = new ReferencedAssets();
        ExportReferencedAssets(movieScene, provider, outDir, refs, visited, log, followSequences: true, followWidgets: false);

        var payload = new
        {
            Name = sequence.Name,
            ClassName = sequence.ExportType,
            PackagePath = GetPakPackagePath(sequence),
            MovieScene = movieScene,
            Sequence = sequenceProps,
            Meshes = refs.Meshes,
            Materials = refs.Materials,
            Textures = refs.Textures,
            TextureJsons = refs.TextureJsons,
            TexturePackagePaths = refs.TexturePackagePaths,
            Curves = refs.Curves,
            Fonts = refs.Fonts,
            FontFaces = refs.FontFaces,
            SubSequences = refs.SubSequences
        };
        var path = Path.Combine(outDir, "sequence.json");
        File.WriteAllText(path, JsonSerializer.Serialize(payload, _jsonOpts));
        return path;
    }

    // ---------------------------------------------------------------- Widget Blueprints

    private static ExportOutcome ExportWidget(UObject widgetClass, IFileProvider? provider, Action<string>? log)
    {
        var name = widgetClass.Name.EndsWith("_C", StringComparison.Ordinal) ? widgetClass.Name[..^2] : widgetClass.Name;
        var outDir = PrepareExportDir("Widget", SanitizeName(name));
        var json = WriteWidgetFiles(widgetClass, provider, outDir, new HashSet<string>(StringComparer.OrdinalIgnoreCase), log);
        var manifestPath = WriteManifestAndQueue("Widget", name, GetPakPackagePath(widgetClass), outDir,
            new Dictionary<string, string> { ["WidgetJson"] = json });
        log?.Invoke($"[Export to Unreal] Exported Widget Blueprint '{name}' -> {outDir}");
        return new ExportOutcome(true, "Widget", name, outDir, manifestPath, $"Exported Widget Blueprint '{name}'");
    }

    private static readonly HashSet<string> WidgetSkipProps = new(StringComparer.Ordinal)
    {
        "Slot", "Slots", "WidgetTree", "Navigation", "ToolTipWidget", "bIsVariable", "DisplayLabel", "CategoryName",
        "bExpandedInDesigner", "bLockedInDesigner", "DesignerFlags", "bCreatedByConstructionScript"
    };

    private static string WriteWidgetFiles(UObject widgetClass, IFileProvider? provider, string outDir, HashSet<string> visited, Action<string>? log)
    {
        Directory.CreateDirectory(outDir);
        var exports = widgetClass.Owner?.GetExports().ToList() ?? [];

        var root = BuildWidgetTree(widgetClass);

        // Default__ object: properties of the UserWidget itself (DesignSizeMode, DesiredSize, ColorAndOpacity, ...)
        var cdo = exports.FirstOrDefault(e => e.Name.StartsWith("Default__", StringComparison.Ordinal) && e.Name.Contains(widgetClass.Name, StringComparison.Ordinal));
        var defaults = cdo is not null ? PropertyJson.Properties(cdo, depth: 0, skip: new HashSet<string>(WidgetSkipProps) { "UberGraphFrame" }) : null;

        // Animations (UWidgetAnimation: MovieScene + AnimationBindings)
        var animations = new List<Dictionary<string, object?>>();
        foreach (var anim in exports.Where(e => e.ExportType == "WidgetAnimation"))
        {
            object? ms = null;
            if (anim.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>("MovieScene") is { IsNull: false } msIdx && msIdx.Load() is UObject msObj)
                ms = PropertyJson.Properties(msObj, depth: 5, skip: SequenceSkipProps);
            animations.Add(new Dictionary<string, object?>
            {
                ["Name"] = anim.Name,
                ["MovieScene"] = ms,
                ["Properties"] = PropertyJson.Properties(anim, depth: 1, skip: new HashSet<string>(SequenceSkipProps) { "MovieScene" })
            });
        }

        var refs = new ReferencedAssets();
        ExportReferencedAssets(root, provider, outDir, refs, visited, log, followSequences: false, followWidgets: true);
        ExportReferencedAssets(defaults, provider, outDir, refs, visited, log, followSequences: false, followWidgets: true);
        ExportReferencedAssets(animations, provider, outDir, refs, visited, log, followSequences: false, followWidgets: true);

        var parentIdx = (widgetClass as CUE4Parse.UE4.Objects.UObject.UStruct)?.SuperStruct
                        ?? widgetClass.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>("SuperStruct");

        var name = widgetClass.Name.EndsWith("_C", StringComparison.Ordinal) ? widgetClass.Name[..^2] : widgetClass.Name;
        var payload = new
        {
            Name = name,
            ClassName = widgetClass.ExportType,
            PackagePath = GetPakPackagePath(widgetClass),
            ParentClass = parentIdx is { IsNull: false } sup ? PropertyJson.Reference(sup, 0) : null,
            Root = root,
            Defaults = defaults,
            Animations = animations,
            Materials = refs.Materials,
            Textures = refs.Textures,
            TextureJsons = refs.TextureJsons,
            TexturePackagePaths = refs.TexturePackagePaths,
            Curves = refs.Curves,
            Fonts = refs.Fonts,
            FontFaces = refs.FontFaces,
            Widgets = refs.Widgets
        };
        var path = Path.Combine(outDir, "widget.json");
        File.WriteAllText(path, JsonSerializer.Serialize(payload, _jsonOpts));
        return path;
    }

    /// <summary>Widget hierarchy of a WidgetBlueprintGeneratedClass as generic dictionaries (also used by the UExplorer designer view).</summary>
    internal static Dictionary<string, object?>? BuildWidgetTree(UObject widgetClass)
    {
        var exports = widgetClass.Owner?.GetExports().ToList() ?? [];
        // WidgetTree: on the generated class ("WidgetTree" property) or as a separate export in the package
        UObject? tree = null;
        if (widgetClass.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>("WidgetTree") is { IsNull: false } wtIdx)
            tree = wtIdx.Load() as UObject;
        tree ??= exports.FirstOrDefault(e => e.ExportType == "WidgetTree");
        if (tree?.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>("RootWidget") is { IsNull: false } rootIdx && rootIdx.Load() is UObject rootWidget)
            return WidgetNode(rootWidget, new HashSet<UObject>(ReferenceEqualityComparer.Instance));
        return null;
    }

    internal static Dictionary<string, object?>? BuildMovieSceneJson(UObject sequence)
    {
        var msIndex = sequence.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>("MovieScene");
        return msIndex is { IsNull: false } && msIndex.Load() is UObject ms ? PropertyJson.Properties(ms, depth: 5, skip: SequenceSkipProps) : null;
    }

    private static Dictionary<string, object?> WidgetNode(UObject widget, HashSet<UObject> visited)
    {
        var node = new Dictionary<string, object?>
        {
            ["Name"] = widget.Name,
            ["Class"] = widget.ExportType,
            // Nested user widgets: class is another WidgetBlueprintGeneratedClass (exported recursively)
            ["ClassRef"] = widget.Class is { } cls
                ? new Dictionary<string, object?>
                {
                    ["$ref"] = $"{cls.Package.Name}.{cls.Name.Text}",
                    ["$name"] = cls.Name.Text,
                    ["$class"] = cls.Class?.Name.Text
                }
                : null,
            ["Properties"] = PropertyJson.Properties(widget, depth: 1, skip: WidgetSkipProps)
        };
        if (!visited.Add(widget))
            return node;

        var children = new List<object>();
        var slots = widget.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex[]>("Slots") ?? [];
        foreach (var slotIdx in slots)
        {
            if (slotIdx.IsNull || slotIdx.Load() is not UObject slot)
                continue;
            var slotProps = PropertyJson.Properties(slot, depth: 0, skip: new HashSet<string>(StringComparer.Ordinal) { "Parent", "Content" });
            Dictionary<string, object?>? child = null;
            if (slot.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>("Content") is { IsNull: false } cIdx && cIdx.Load() is UObject content)
                child = WidgetNode(content, visited);
            if (child is null)
                continue;
            child["SlotClass"] = slot.ExportType;
            child["Slot"] = slotProps;
            children.Add(child);
        }
        node["Children"] = children;
        return node;
    }
}
