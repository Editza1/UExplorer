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
        public readonly Dictionary<string, string> TexturePackagePaths = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> SubSequences = new(StringComparer.OrdinalIgnoreCase);
        public readonly Dictionary<string, string> Widgets = new(StringComparer.OrdinalIgnoreCase);
    }

    /// <summary>Walks a converted JSON tree and exports referenced meshes / materials / textures / sequences / widgets next to it.</summary>
    private static void ExportReferencedAssets(object? node, IFileProvider? provider, string outDir, ReferencedAssets refs,
        HashSet<string> visitedSequences, Action<string>? log, bool followSequences, bool followWidgets)
    {
        switch (node)
        {
            case Dictionary<string, object?> dict:
            {
                if (dict.TryGetValue("$ref", out var r) && r is string path && path != "None" && provider is not null)
                {
                    var cls = dict.TryGetValue("$class", out var c) ? c as string ?? "" : "";
                    TryExportReference(path, cls, provider, outDir, refs, visitedSequences, log, followSequences, followWidgets);
                }
                foreach (var v in dict.Values)
                    ExportReferencedAssets(v, provider, outDir, refs, visitedSequences, log, followSequences, followWidgets);
                break;
            }
            case List<object?> list:
                foreach (var v in list)
                    ExportReferencedAssets(v, provider, outDir, refs, visitedSequences, log, followSequences, followWidgets);
                break;
        }
    }

    private static void TryExportReference(string path, string cls, IFileProvider provider, string outDir, ReferencedAssets refs,
        HashSet<string> visitedSequences, Action<string>? log, bool followSequences, bool followWidgets)
    {
        try
        {
            if (cls is "StaticMesh" && !refs.Meshes.ContainsKey(path))
            {
                if (provider.LoadPackageObject(path) is UStaticMesh sm)
                {
                    var dir = Path.Combine(outDir, "Meshes", SanitizeName(sm.Name));
                    Directory.CreateDirectory(dir);
                    refs.Meshes[path] = WriteStaticMeshFiles(sm, dir, Path.Combine(outDir, "Materials"), new Dictionary<string, string>());
                }
            }
            else if (cls.StartsWith("Material", StringComparison.Ordinal) && !cls.StartsWith("MaterialParameterCollection", StringComparison.Ordinal) &&
                     !refs.Materials.ContainsKey(path))
            {
                if (provider.LoadPackageObject(path) is UUnrealMaterial mat)
                {
                    var asset = new MaterialAsset(mat);
                    var dir = Path.Combine(outDir, "Materials", GetUniqueMaterialExportName(asset));
                    Directory.CreateDirectory(dir);
                    refs.Materials[path] = WriteMaterialFiles(asset, dir).MatJsonPath;
                }
            }
            else if (cls.StartsWith("Texture", StringComparison.Ordinal) && !refs.Textures.ContainsKey(path))
            {
                if (provider.LoadPackageObject(path) is UTexture tex && TrySaveTexturePng(tex, Path.Combine(outDir, "Textures")) is { } png)
                {
                    refs.Textures[path] = png;
                    refs.TexturePackagePaths[path] = GetPakPackagePath(tex);
                }
            }
            else if (followSequences && cls is "LevelSequence" && visitedSequences.Add(path))
            {
                if (provider.LoadPackageObject(path) is { } seq)
                    refs.SubSequences[path] = WriteLevelSequenceFiles(seq, provider, Path.Combine(outDir, "SubSequences", SanitizeName(seq.Name)), visitedSequences, log);
            }
            else if (followWidgets && cls is "WidgetBlueprintGeneratedClass" && visitedSequences.Add(path))
            {
                if (provider.LoadPackageObject(path) is { } wbp)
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
            TexturePackagePaths = refs.TexturePackagePaths,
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
        var animations = new List<object>();
        foreach (var anim in exports.Where(e => e.ExportType == "WidgetAnimation"))
        {
            object? ms = null;
            if (anim.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>("MovieScene") is { IsNull: false } msIdx && msIdx.Load() is UObject msObj)
                ms = PropertyJson.Properties(msObj, depth: 5, skip: SequenceSkipProps);
            animations.Add(new
            {
                Name = anim.Name,
                MovieScene = ms,
                Properties = PropertyJson.Properties(anim, depth: 1, skip: new HashSet<string>(SequenceSkipProps) { "MovieScene" })
            });
        }

        var refs = new ReferencedAssets();
        ExportReferencedAssets(root, provider, outDir, refs, visited, log, followSequences: false, followWidgets: true);
        ExportReferencedAssets(defaults, provider, outDir, refs, visited, log, followSequences: false, followWidgets: true);

        var name = widgetClass.Name.EndsWith("_C", StringComparison.Ordinal) ? widgetClass.Name[..^2] : widgetClass.Name;
        var payload = new
        {
            Name = name,
            ClassName = widgetClass.ExportType,
            PackagePath = GetPakPackagePath(widgetClass),
            ParentClass = widgetClass.GetOrDefault<CUE4Parse.UE4.Objects.UObject.FPackageIndex?>("SuperStruct") is { IsNull: false } sup ? PropertyJson.Reference(sup, 0) : null,
            Root = root,
            Defaults = defaults,
            Animations = animations,
            Materials = refs.Materials,
            Textures = refs.Textures,
            TexturePackagePaths = refs.TexturePackagePaths,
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
