using System.Collections;
using System.Reflection;
using CUE4Parse.UE4.Assets;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Assets.Objects.Properties;
using CUE4Parse.UE4.Objects.Core.i18N;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Objects.UObject;

namespace UExplorer.Export;

/// <summary>
/// Converts cooked UObject property values into plain JSON-able values that the UE5 plugin can turn back into ImportText.
/// structs -> dictionary (field/property name -> value), arrays -> list, object references -> { "$ref": path, "$class": class, "$name": name },
/// enums -> enum value name, FText -> { "$text": string }.
/// </summary>
public static class PropertyJson
{
    public static Dictionary<string, object?> Properties(UObject obj, int depth = 2, ISet<string>? skip = null)
    {
        var result = new Dictionary<string, object?>(StringComparer.Ordinal);
        foreach (var tag in obj.Properties)
        {
            var name = tag.Name.Text;
            if (skip is not null && skip.Contains(name))
                continue;
            if (tag.ArrayIndex > 0)
                name = $"{name}[{tag.ArrayIndex}]";
            try
            {
                result[name] = Convert(tag.Tag, depth);
            }
            catch (Exception e)
            {
                result[name] = $"<error {e.Message}>";
            }
        }
        return result;
    }

    public static Dictionary<string, object?> Properties(FStructFallback fb, int depth)
    {
        var result = new Dictionary<string, object?>(StringComparer.Ordinal);
        foreach (var tag in fb.Properties)
        {
            var name = tag.ArrayIndex > 0 ? $"{tag.Name.Text}[{tag.ArrayIndex}]" : tag.Name.Text;
            try { result[name] = Convert(tag.Tag, depth); }
            catch (Exception e) { result[name] = $"<error {e.Message}>"; }
        }
        return result;
    }

    public static object? Convert(object? value, int depth)
    {
        switch (value)
        {
            case null:
                return null;
            case FPropertyTagType tagType:
                return Convert(tagType.GenericValue, depth);
            case string or bool or byte or sbyte or short or ushort or int or uint or long or ulong or float or double:
                return value;
            case FName n:
                return n.Text;
            case FText t:
                return new Dictionary<string, object?> { ["$text"] = t.Text };
            case FGuid g:
                return g.ToString();
            case FPackageIndex idx:
                return Reference(idx, depth);
            case FSoftObjectPath sp:
                return new Dictionary<string, object?> { ["$ref"] = sp.AssetPathName.Text, ["$sub"] = sp.SubPathString };
            case FScriptStruct ss:
                return Convert(ss.StructType, depth);
            case FStructFallback fb:
                return Properties(fb, depth);
            case UScriptArray arr:
                return arr.Properties.Select(p => Convert(p, depth)).ToList();
            case UScriptMap map:
                return map.Properties.Select(kv => new Dictionary<string, object?> { ["Key"] = Convert(kv.Key, depth), ["Value"] = Convert(kv.Value, depth) }).ToList();
            case Enum e:
                return e.ToString();
            case IEnumerable enumerable and not IDictionary:
                return enumerable.Cast<object?>().Select(v => Convert(v, depth)).ToList();
        }

        // Native IUStruct (FVector, FLinearColor, FVector2D, FRotator, FMovieSceneChannel<T>, ...): public fields / properties
        var type = value.GetType();
        if (type.IsPrimitive)
            return value;
        var dict = new Dictionary<string, object?>(StringComparer.Ordinal);
        foreach (var f in type.GetFields(BindingFlags.Public | BindingFlags.Instance))
        {
            try { dict[f.Name] = Convert(f.GetValue(value), depth); } catch { }
        }
        if (dict.Count == 0)
        {
            foreach (var p in type.GetProperties(BindingFlags.Public | BindingFlags.Instance))
            {
                if (p.GetIndexParameters().Length > 0) continue;
                try { dict[p.Name] = Convert(p.GetValue(value), depth); } catch { }
            }
        }
        return dict.Count > 0 ? dict : value.ToString();
    }

    public static Dictionary<string, object?>? Reference(FPackageIndex idx, int depth)
    {
        if (idx.IsNull)
            return null;
        var resolved = idx.ResolvedObject;
        if (resolved is null)
            return new Dictionary<string, object?> { ["$ref"] = "None" };
        var dict = new Dictionary<string, object?>
        {
            ["$ref"] = $"{resolved.Package.Name}.{resolved.Name.Text}",
            ["$name"] = resolved.Name.Text,
            ["$class"] = resolved.Class?.Name.Text
        };
        // Inline objects that live inside the same package (subobjects / templates), a couple of levels deep
        if (idx.IsExport && depth > 0)
        {
            try
            {
                if (idx.Load() is UObject inner)
                    dict["$props"] = Properties(inner, depth - 1);
            }
            catch { }
        }
        return dict;
    }

    public static string? RefPath(object? value) => value is Dictionary<string, object?> d && d.TryGetValue("$ref", out var r) ? r as string : null;
}
