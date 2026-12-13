using System.Numerics;
using CUE4Parse.FileProvider;
using CUE4Parse.UE4.Assets.Exports;
using CUE4Parse.UE4.Assets.Exports.Texture;
using ImGuiNET;
using UExplorer.Export;
using UExplorer.Rendering;
using Vortice.Direct3D11;

namespace UExplorer.UI.Editors;

/// <summary>Small helpers over the generic property dictionaries produced by <see cref="PropertyJson"/>.</summary>
internal static class Pj
{
    public static object? Get(object? o, params string[] path)
    {
        foreach (var key in path)
        {
            if (o is not Dictionary<string, object?> d || !d.TryGetValue(key, out o))
                return null;
        }
        return o;
    }

    public static Dictionary<string, object?>? Obj(object? o, params string[] path) => Get(o, path) as Dictionary<string, object?>;
    public static List<object?> List(object? o, params string[] path) => Get(o, path) as List<object?> ?? [];

    public static float Num(object? o, float fallback = 0f) => o switch
    {
        float f => f,
        double d => (float) d,
        int i => i,
        long l => l,
        byte b => b,
        short s => s,
        uint u => u,
        bool bo => bo ? 1f : 0f,
        _ => fallback
    };

    public static string Str(object? o) => o switch
    {
        null => "",
        string s => s,
        Dictionary<string, object?> d when d.TryGetValue("$text", out var t) => t as string ?? "",
        Dictionary<string, object?> d when d.TryGetValue("$ref", out var r) => r as string ?? "",
        _ => o.ToString() ?? ""
    };

    public static string EnumValue(object? o)
    {
        var s = Str(o);
        var i = s.LastIndexOf("::", StringComparison.Ordinal);
        return i >= 0 ? s[(i + 2)..] : s;
    }

    public static Vector2 Vec2(object? o, Vector2 fallback) =>
        o is Dictionary<string, object?> d && (d.ContainsKey("X") || d.ContainsKey("Y"))
            ? new Vector2(Num(Get(d, "X"), fallback.X), Num(Get(d, "Y"), fallback.Y))
            : fallback;

    /// <summary>FLinearColor / FSlateColor (SpecifiedColor) -> display (sRGB) color.</summary>
    public static Vector4 Color(object? o, Vector4 fallback)
    {
        if (o is not Dictionary<string, object?> d) return fallback;
        if (d.TryGetValue("SpecifiedColor", out var spec)) d = spec as Dictionary<string, object?> ?? d;
        if (!d.ContainsKey("R")) return fallback;
        static float Srgb(float v) => MathF.Pow(Math.Clamp(v, 0f, 1f), 1f / 2.2f);
        return new Vector4(Srgb(Num(Get(d, "R"), 1f)), Srgb(Num(Get(d, "G"), 1f)), Srgb(Num(Get(d, "B"), 1f)), Math.Clamp(Num(Get(d, "A"), 1f), 0f, 1f));
    }

    public static (float L, float T, float R, float B) Margin(object? o)
    {
        if (o is not Dictionary<string, object?> d) return (0, 0, 0, 0);
        return (Num(Get(d, "Left")), Num(Get(d, "Top")), Num(Get(d, "Right")), Num(Get(d, "Bottom")));
    }
}

/// <summary>UMG designer-style preview of a cooked Widget Blueprint (hierarchy | designer canvas | details).</summary>
public sealed class WidgetDesignerView
{
    private readonly UObject _widgetClass;
    private readonly IFileProvider _provider;
    private readonly Dictionary<string, object?>? _root;
    private Dictionary<string, object?>? _selected;
    private readonly Dictionary<string, ID3D11ShaderResourceView?> _textures = new(StringComparer.OrdinalIgnoreCase);
    private int _resolution;
    private static readonly (string Label, Vector2 Size)[] Resolutions =
    [
        ("1920x1080", new Vector2(1920, 1080)), ("1280x720", new Vector2(1280, 720)), ("2560x1440", new Vector2(2560, 1440)), ("1080x1920", new Vector2(1080, 1920))
    ];
    private readonly List<(Dictionary<string, object?> Node, Vector4 Rect)> _arranged = [];

    public WidgetDesignerView(UObject widgetClass, IFileProvider provider)
    {
        _widgetClass = widgetClass;
        _provider = provider;
        try { _root = UnrealBridgeExporter.BuildWidgetTree(widgetClass); } catch { _root = null; }
    }

    public void Draw()
    {
        var avail = ImGui.GetContentRegionAvail();
        var hierW = Math.Clamp(avail.X * 0.2f, 200f, 300f);
        var detW = Math.Clamp(avail.X * 0.25f, 260f, 380f);
        var canvasW = Math.Max(200f, avail.X - hierW - detW - 12f);

        ImGui.BeginChild("##WdgHierarchy", new Vector2(hierW, avail.Y), ImGuiChildFlags.Borders);
        ImGui.TextDisabled("Hierarchy");
        ImGui.Separator();
        if (_root is null) ImGui.TextDisabled("No WidgetTree found in this class.");
        else DrawHierarchy(_root);
        ImGui.EndChild();
        ImGui.SameLine();

        ImGui.BeginChild("##WdgCanvas", new Vector2(canvasW, avail.Y), ImGuiChildFlags.Borders, ImGuiWindowFlags.NoScrollbar | ImGuiWindowFlags.NoScrollWithMouse);
        ImGui.SetNextItemWidth(120);
        if (ImGui.BeginCombo("##WdgRes", Resolutions[_resolution].Label))
        {
            for (var i = 0; i < Resolutions.Length; i++)
                if (ImGui.Selectable(Resolutions[i].Label, i == _resolution)) _resolution = i;
            ImGui.EndCombo();
        }
        ImGui.SameLine();
        ImGui.TextDisabled("Designer (approximate UMG layout)");
        DrawCanvas();
        ImGui.EndChild();
        ImGui.SameLine();

        ImGui.BeginChild("##WdgDetails", new Vector2(detW, avail.Y), ImGuiChildFlags.Borders);
        DrawDetails();
        ImGui.EndChild();
    }

    private void DrawHierarchy(Dictionary<string, object?> node)
    {
        var name = Pj.Str(Pj.Get(node, "Name"));
        var cls = Pj.Str(Pj.Get(node, "Class"));
        var children = Pj.List(node, "Children");
        var flags = ImGuiTreeNodeFlags.OpenOnArrow | ImGuiTreeNodeFlags.DefaultOpen | ImGuiTreeNodeFlags.SpanFullWidth;
        if (children.Count == 0) flags |= ImGuiTreeNodeFlags.Leaf;
        if (ReferenceEquals(node, _selected)) flags |= ImGuiTreeNodeFlags.Selected;
        var open = ImGui.TreeNodeEx($"{name}##{node.GetHashCode()}", flags);
        if (ImGui.IsItemClicked()) _selected = node;
        ImGui.SameLine();
        ImGui.TextDisabled(cls);
        if (open)
        {
            foreach (var c in children)
                if (c is Dictionary<string, object?> cd) DrawHierarchy(cd);
            ImGui.TreePop();
        }
    }

    private void DrawCanvas()
    {
        var region = ImGui.GetContentRegionAvail();
        var origin = ImGui.GetCursorScreenPos();
        var design = Resolutions[_resolution].Size;
        var scale = MathF.Min(region.X / design.X, region.Y / design.Y) * 0.96f;
        var frameSize = design * scale;
        var frameMin = origin + (region - frameSize) * 0.5f;
        var dl = ImGui.GetWindowDrawList();
        dl.AddRectFilled(origin, origin + region, ImGui.GetColorU32(new Vector4(0.07f, 0.07f, 0.08f, 1f)));
        dl.AddRectFilled(frameMin, frameMin + frameSize, ImGui.GetColorU32(new Vector4(0.13f, 0.13f, 0.14f, 1f)));
        dl.PushClipRect(frameMin, frameMin + frameSize, true);

        _arranged.Clear();
        if (_root is not null)
            Arrange(_root, new Vector4(0, 0, design.X, design.Y));

        Vector2 ToScreen(float x, float y) => frameMin + new Vector2(x, y) * scale;
        Dictionary<string, object?>? hovered = null;
        var mouse = ImGui.GetMousePos();
        foreach (var (node, r) in _arranged)
        {
            var a = ToScreen(r.X, r.Y);
            var b = ToScreen(r.X + r.Z, r.Y + r.W);
            DrawWidget(dl, node, a, b, scale);
            if (mouse.X >= a.X && mouse.Y >= a.Y && mouse.X <= b.X && mouse.Y <= b.Y)
                hovered = node;
        }
        foreach (var (node, r) in _arranged)
        {
            var a = ToScreen(r.X, r.Y);
            var b = ToScreen(r.X + r.Z, r.Y + r.W);
            if (ReferenceEquals(node, _selected))
                dl.AddRect(a, b, ImGui.GetColorU32(new Vector4(0.93f, 0.62f, 0.11f, 1f)), 0f, ImDrawFlags.None, 2f);
            else if (ReferenceEquals(node, hovered))
                dl.AddRect(a, b, ImGui.GetColorU32(new Vector4(1f, 1f, 1f, 0.35f)));
        }
        dl.PopClipRect();
        dl.AddRect(frameMin, frameMin + frameSize, ImGui.GetColorU32(new Vector4(0.35f, 0.35f, 0.38f, 1f)));

        ImGui.InvisibleButton("##WdgCanvasHit", region);
        if (ImGui.IsItemClicked() && hovered is not null)
            _selected = hovered;
    }

    // ------------------------------------------------------------ layout (Slate rules, simplified)

    private static Vector2 Desired(Dictionary<string, object?> node)
    {
        var cls = Pj.Str(Pj.Get(node, "Class"));
        var props = Pj.Obj(node, "Properties");
        var children = Pj.List(node, "Children").OfType<Dictionary<string, object?>>().Where(IsVisible).ToList();
        switch (cls)
        {
            case "Image":
                return Pj.Vec2(Pj.Get(props, "Brush", "ImageSize"), new Vector2(32, 32));
            case "TextBlock":
            case "RichTextBlock":
            {
                var text = Pj.Str(Pj.Get(props, "Text"));
                var size = Pj.Num(Pj.Get(props, "Font", "Size"), 24f) * 96f / 72f;
                var lines = Math.Max(1, text.Split('\n').Length);
                var longest = text.Split('\n').Select(l => l.Length).DefaultIfEmpty(0).Max();
                return new Vector2(longest * size * 0.55f, lines * size * 1.2f);
            }
            case "Spacer":
                return Pj.Vec2(Pj.Get(props, "Size"), new Vector2(1, 1));
            case "SizeBox":
            {
                var inner = children.Count > 0 ? Desired(children[0]) : Vector2.Zero;
                if (Pj.Num(Pj.Get(props, "bOverride_WidthOverride")) > 0) inner.X = Pj.Num(Pj.Get(props, "WidthOverride"), inner.X);
                if (Pj.Num(Pj.Get(props, "bOverride_HeightOverride")) > 0) inner.Y = Pj.Num(Pj.Get(props, "HeightOverride"), inner.Y);
                return inner;
            }
            case "HorizontalBox":
                return children.Aggregate(Vector2.Zero, (acc, c) => { var d = Desired(c) + PadSize(c); return new Vector2(acc.X + d.X, MathF.Max(acc.Y, d.Y)); });
            case "VerticalBox":
                return children.Aggregate(Vector2.Zero, (acc, c) => { var d = Desired(c) + PadSize(c); return new Vector2(MathF.Max(acc.X, d.X), acc.Y + d.Y); });
            default:
            {
                var d = children.Aggregate(Vector2.Zero, (acc, c) => Vector2.Max(acc, Desired(c) + PadSize(c)));
                var (l, t, r, b) = Pj.Margin(Pj.Get(props, "Padding"));
                return d + new Vector2(l + r, t + b);
            }
        }
    }

    private static Vector2 PadSize(Dictionary<string, object?> child)
    {
        var (l, t, r, b) = Pj.Margin(Pj.Get(child, "Slot", "Padding"));
        return new Vector2(l + r, t + b);
    }

    private static bool IsVisible(Dictionary<string, object?> node)
    {
        var vis = Pj.EnumValue(Pj.Get(node, "Properties", "Visibility"));
        return vis is not ("Collapsed" or "Hidden");
    }

    private static Vector4 AlignIn(Vector4 r, Vector2 desired, string h, string v)
    {
        float x = r.X, y = r.Y, w = r.Z, hgt = r.W;
        switch (h)
        {
            case "HAlign_Left": w = MathF.Min(desired.X, r.Z); break;
            case "HAlign_Center": w = MathF.Min(desired.X, r.Z); x = r.X + (r.Z - w) * 0.5f; break;
            case "HAlign_Right": w = MathF.Min(desired.X, r.Z); x = r.X + r.Z - w; break;
        }
        switch (v)
        {
            case "VAlign_Top": hgt = MathF.Min(desired.Y, r.W); break;
            case "VAlign_Center": hgt = MathF.Min(desired.Y, r.W); y = r.Y + (r.W - hgt) * 0.5f; break;
            case "VAlign_Bottom": hgt = MathF.Min(desired.Y, r.W); y = r.Y + r.W - hgt; break;
        }
        return new Vector4(x, y, w, hgt);
    }

    private static Vector4 Shrink(Vector4 r, (float L, float T, float R, float B) m) =>
        new(r.X + m.L, r.Y + m.T, MathF.Max(0, r.Z - m.L - m.R), MathF.Max(0, r.W - m.T - m.B));

    private void Arrange(Dictionary<string, object?> node, Vector4 rect)
    {
        if (!IsVisible(node)) return;
        _arranged.Add((node, rect));
        var cls = Pj.Str(Pj.Get(node, "Class"));
        var props = Pj.Obj(node, "Properties");
        var children = Pj.List(node, "Children").OfType<Dictionary<string, object?>>().Where(IsVisible).ToList();
        if (children.Count == 0) return;

        switch (cls)
        {
            case "CanvasPanel":
                foreach (var c in children)
                {
                    var layout = Pj.Obj(c, "Slot", "LayoutData");
                    var off = Pj.Margin(Pj.Get(layout, "Offsets"));
                    if (layout is null || Pj.Get(layout, "Offsets") is null) off = (0, 0, 100, 30);
                    var amin = Pj.Vec2(Pj.Get(layout, "Anchors", "Minimum"), Vector2.Zero);
                    var amax = Pj.Vec2(Pj.Get(layout, "Anchors", "Maximum"), Vector2.Zero);
                    var align = Pj.Vec2(Pj.Get(layout, "Alignment"), Vector2.Zero);
                    var auto = Pj.Num(Pj.Get(c, "Slot", "bAutoSize")) > 0;
                    var desired = auto ? Desired(c) : Vector2.Zero;
                    float x, w, y, h;
                    var ax0 = rect.X + amin.X * rect.Z; var ax1 = rect.X + amax.X * rect.Z;
                    var ay0 = rect.Y + amin.Y * rect.W; var ay1 = rect.Y + amax.Y * rect.W;
                    if (MathF.Abs(amax.X - amin.X) < 1e-4f) { w = auto ? desired.X : off.R; x = ax0 + off.L - align.X * w; }
                    else { x = ax0 + off.L; w = ax1 - off.R - x; }
                    if (MathF.Abs(amax.Y - amin.Y) < 1e-4f) { h = auto ? desired.Y : off.B; y = ay0 + off.T - align.Y * h; }
                    else { y = ay0 + off.T; h = ay1 - off.B - y; }
                    Arrange(c, new Vector4(x, y, MathF.Max(0, w), MathF.Max(0, h)));
                }
                break;
            case "HorizontalBox":
            case "VerticalBox":
            {
                var horizontal = cls == "HorizontalBox";
                var total = horizontal ? rect.Z : rect.W;
                float fixedSum = 0, fillSum = 0;
                foreach (var c in children)
                {
                    var rule = Pj.EnumValue(Pj.Get(c, "Slot", "Size", "SizeRule"));
                    var d = Desired(c) + PadSize(c);
                    if (rule == "Fill") fillSum += Pj.Num(Pj.Get(c, "Slot", "Size", "Value"), 1f);
                    else fixedSum += horizontal ? d.X : d.Y;
                }
                var remain = MathF.Max(0, total - fixedSum);
                var cursor = horizontal ? rect.X : rect.Y;
                foreach (var c in children)
                {
                    var rule = Pj.EnumValue(Pj.Get(c, "Slot", "Size", "SizeRule"));
                    var d = Desired(c);
                    var pad = Pj.Margin(Pj.Get(c, "Slot", "Padding"));
                    var span = rule == "Fill"
                        ? remain * Pj.Num(Pj.Get(c, "Slot", "Size", "Value"), 1f) / MathF.Max(1e-4f, fillSum)
                        : (horizontal ? d.X + pad.L + pad.R : d.Y + pad.T + pad.B);
                    var cell = horizontal ? new Vector4(cursor, rect.Y, span, rect.W) : new Vector4(rect.X, cursor, rect.Z, span);
                    cell = Shrink(cell, pad);
                    var h = Pj.EnumValue(Pj.Get(c, "Slot", "HorizontalAlignment"));
                    var v = Pj.EnumValue(Pj.Get(c, "Slot", "VerticalAlignment"));
                    Arrange(c, AlignIn(cell, d, horizontal ? "HAlign_Fill" : h, horizontal ? v : "VAlign_Fill"));
                    cursor += span;
                }
                break;
            }
            case "WidgetSwitcher":
            {
                var idx = (int) Pj.Num(Pj.Get(props, "ActiveWidgetIndex"));
                if (idx >= 0 && idx < children.Count)
                    Arrange(children[idx], rect);
                break;
            }
            default:
            {
                // Overlay / Border / Button / SizeBox / ScaleBox / ScrollBox / NamedSlot / user widgets: children share the rect
                var inner = Shrink(rect, Pj.Margin(Pj.Get(props, "Padding")));
                foreach (var c in children)
                {
                    var cell = Shrink(inner, Pj.Margin(Pj.Get(c, "Slot", "Padding")));
                    var h = Pj.EnumValue(Pj.Get(c, "Slot", "HorizontalAlignment"));
                    var v = Pj.EnumValue(Pj.Get(c, "Slot", "VerticalAlignment"));
                    if (string.IsNullOrEmpty(h)) h = Pj.EnumValue(Pj.Get(props, "HorizontalAlignment"));
                    if (string.IsNullOrEmpty(v)) v = Pj.EnumValue(Pj.Get(props, "VerticalAlignment"));
                    Arrange(c, AlignIn(cell, Desired(c), h, v));
                }
                break;
            }
        }
    }

    // ------------------------------------------------------------ drawing

    private ID3D11ShaderResourceView? TextureFor(string refPath)
    {
        if (string.IsNullOrEmpty(refPath) || refPath == "None") return null;
        if (_textures.TryGetValue(refPath, out var cached)) return cached;
        ID3D11ShaderResourceView? srv = null;
        try
        {
            if (_provider.LoadPackageObject(refPath) is UTexture tex && D3D11NativeShaderDevice.Shared is { } device)
                srv = NativeTextureCache.Get(device.Device, tex);
        }
        catch { }
        _textures[refPath] = srv;
        return srv;
    }

    private void DrawBrush(ImDrawListPtr dl, object? brush, Vector4 tint, Vector2 a, Vector2 b)
    {
        if (brush is null) return;
        var drawAs = Pj.EnumValue(Pj.Get(brush, "DrawAs"));
        if (drawAs == "NoDrawType") return;
        var color = tint * Pj.Color(Pj.Get(brush, "TintColor"), Vector4.One);
        var res = Pj.Obj(brush, "ResourceObject");
        var resClass = Pj.Str(Pj.Get(res, "$class"));
        var refPath = Pj.Str(Pj.Get(res, "$ref"));
        var col = ImGui.GetColorU32(color);
        if (resClass.StartsWith("Texture", StringComparison.Ordinal) && TextureFor(refPath) is { } srv)
        {
            dl.AddImage(srv.NativePointer, a, b, Vector2.Zero, Vector2.One, col);
            return;
        }
        var rounded = drawAs == "RoundedBox";
        dl.AddRectFilled(a, b, col, rounded ? 6f : 0f);
        if (resClass.StartsWith("Material", StringComparison.Ordinal) && b.X - a.X > 30)
            dl.AddText(a + new Vector2(3, 2), ImGui.GetColorU32(new Vector4(0, 0, 0, 0.6f)), "M " + Pj.Str(Pj.Get(res, "$name")));
    }

    private void DrawWidget(ImDrawListPtr dl, Dictionary<string, object?> node, Vector2 a, Vector2 b, float scale)
    {
        var cls = Pj.Str(Pj.Get(node, "Class"));
        var props = Pj.Obj(node, "Properties");
        var opacity = Pj.Num(Pj.Get(props, "RenderOpacity"), 1f);
        var color = Pj.Color(Pj.Get(props, "ColorAndOpacity"), Vector4.One);
        color.W *= opacity;
        switch (cls)
        {
            case "Image":
                DrawBrush(dl, Pj.Get(props, "Brush"), color, a, b);
                break;
            case "Border":
                DrawBrush(dl, Pj.Get(props, "Background"), Pj.Color(Pj.Get(props, "BrushColor"), Vector4.One) * new Vector4(1, 1, 1, opacity), a, b);
                break;
            case "Button":
                DrawBrush(dl, Pj.Get(props, "WidgetStyle", "Normal"), Pj.Color(Pj.Get(props, "BackgroundColor"), Vector4.One) * new Vector4(1, 1, 1, opacity), a, b);
                break;
            case "ProgressBar":
            {
                var pct = Math.Clamp(Pj.Num(Pj.Get(props, "Percent"), 0.5f), 0f, 1f);
                DrawBrush(dl, Pj.Get(props, "WidgetStyle", "BackgroundImage"), new Vector4(1, 1, 1, opacity), a, b);
                var fill = Pj.Color(Pj.Get(props, "FillColorAndOpacity"), new Vector4(0.2f, 0.5f, 1f, 1f));
                dl.AddRectFilled(a, new Vector2(a.X + (b.X - a.X) * pct, b.Y), ImGui.GetColorU32(fill * new Vector4(1, 1, 1, opacity)));
                break;
            }
            case "TextBlock":
            case "RichTextBlock":
            case "EditableText":
            case "EditableTextBox":
            {
                var text = Pj.Str(Pj.Get(props, "Text"));
                if (string.IsNullOrEmpty(text)) text = Pj.Str(Pj.Get(props, "HintText"));
                var size = MathF.Max(6f, Pj.Num(Pj.Get(props, "Font", "Size"), 24f) * 96f / 72f * scale);
                var just = Pj.EnumValue(Pj.Get(props, "Justification"));
                var font = Ue52StyleAndIcons.RegularFont;
                var textSize = ImGui.CalcTextSize(text) * (size / ImGui.GetFontSize());
                var pos = a;
                if (just == "Center") pos.X = (a.X + b.X - textSize.X) * 0.5f;
                else if (just == "Right") pos.X = b.X - textSize.X;
                dl.AddText(font, size, pos, ImGui.GetColorU32(color), text);
                break;
            }
            default:
                if (Pj.List(node, "Children").Count == 0)
                    dl.AddRect(a, b, ImGui.GetColorU32(new Vector4(1f, 1f, 1f, 0.15f)));
                break;
        }
    }

    private void DrawDetails()
    {
        ImGui.TextDisabled("Details");
        ImGui.Separator();
        if (_selected is null)
        {
            ImGui.TextDisabled("Select a widget in the hierarchy or designer.");
            return;
        }
        ImGui.Text(Pj.Str(Pj.Get(_selected, "Name")));
        ImGui.TextDisabled(Pj.Str(Pj.Get(_selected, "Class")));
        if (Pj.Get(_selected, "SlotClass") is { } slotCls)
            ImGui.TextDisabled($"Slot: {Pj.Str(slotCls)}");
        ImGui.Separator();
        if (ImGui.CollapsingHeader("Slot", ImGuiTreeNodeFlags.DefaultOpen))
            DrawValue("Slot", Pj.Get(_selected, "Slot"));
        if (ImGui.CollapsingHeader("Properties", ImGuiTreeNodeFlags.DefaultOpen))
            DrawValue("Properties", Pj.Get(_selected, "Properties"));
    }

    internal static void DrawValue(string label, object? v, int depth = 0)
    {
        switch (v)
        {
            case Dictionary<string, object?> d when d.ContainsKey("$ref"):
                ImGui.TextWrapped($"{label}: {Pj.Str(d["$ref"])}");
                break;
            case Dictionary<string, object?> d when d.ContainsKey("$text"):
                ImGui.TextWrapped($"{label}: \"{Pj.Str(d["$text"])}\"");
                break;
            case Dictionary<string, object?> d:
                if (depth == 0)
                {
                    foreach (var (k, val) in d) DrawValue(k, val, depth + 1);
                }
                else if (ImGui.TreeNode($"{label}##{d.GetHashCode()}"))
                {
                    foreach (var (k, val) in d) DrawValue(k, val, depth + 1);
                    ImGui.TreePop();
                }
                break;
            case List<object?> l:
                if (ImGui.TreeNode($"{label} [{l.Count}]##{l.GetHashCode()}"))
                {
                    for (var i = 0; i < l.Count && i < 200; i++) DrawValue($"[{i}]", l[i], depth + 1);
                    ImGui.TreePop();
                }
                break;
            default:
                ImGui.TextWrapped($"{label}: {Pj.Str(v)}");
                break;
        }
    }
}

/// <summary>Sequencer-style read-only view of a cooked Level Sequence: bindings / tracks / channels with sections and keys on a timeline.</summary>
public sealed class SequencerView
{
    private sealed class Row
    {
        public required string Label;
        public int Indent;
        public List<(int Start, int End, bool Open)> Sections = [];
        public List<int> Keys = [];
        public List<(int Frame, float Value)> Curve = [];
        public bool IsHeader;
    }

    private readonly List<Row> _rows = [];
    private readonly int _tickNum = 24000, _tickDen = 1, _dispNum = 30, _dispDen = 1;
    private readonly int _start, _end;
    private float _playhead;
    private float _zoom = 1f;
    private readonly string? _error;

    public SequencerView(UObject sequence)
    {
        Dictionary<string, object?>? ms = null;
        try { ms = UnrealBridgeExporter.BuildMovieSceneJson(sequence); } catch (Exception e) { _error = e.Message; }
        if (ms is null)
        {
            _error ??= "No MovieScene in this sequence.";
            return;
        }
        _tickNum = (int) Pj.Num(Pj.Get(ms, "TickResolution", "Numerator"), 24000);
        _tickDen = Math.Max(1, (int) Pj.Num(Pj.Get(ms, "TickResolution", "Denominator"), 1));
        _dispNum = (int) Pj.Num(Pj.Get(ms, "DisplayRate", "Numerator"), 30);
        _dispDen = Math.Max(1, (int) Pj.Num(Pj.Get(ms, "DisplayRate", "Denominator"), 1));
        var range = Pj.Obj(ms, "PlaybackRange", "Value") ?? Pj.Obj(ms, "PlaybackRange");
        _start = (int) Pj.Num(Pj.Get(range, "LowerBound", "Value", "Value"));
        _end = (int) Pj.Num(Pj.Get(range, "UpperBound", "Value", "Value"), _start + _tickNum * 5);
        if (_end <= _start) _end = _start + _tickNum * 5;
        _playhead = _start;

        var names = new Dictionary<string, string>(StringComparer.OrdinalIgnoreCase);
        foreach (var p in Pj.List(ms, "Possessables")) names[Pj.Str(Pj.Get(p, "Guid"))] = Pj.Str(Pj.Get(p, "Name"));
        foreach (var p in Pj.List(ms, "Spawnables")) names[Pj.Str(Pj.Get(p, "Guid"))] = Pj.Str(Pj.Get(p, "Name")) + " (spawnable)";

        if (Pj.Get(ms, "CameraCutTrack") is Dictionary<string, object?> cut)
            AddTrack(cut, 0, names);
        foreach (var t in Pj.List(ms, "MasterTracks").Concat(Pj.List(ms, "Tracks")))
            if (t is Dictionary<string, object?> td) AddTrack(td, 0, names);
        foreach (var b in Pj.List(ms, "ObjectBindings"))
        {
            var guid = Pj.Str(Pj.Get(b, "ObjectGuid"));
            var label = names.TryGetValue(guid, out var n) ? n : Pj.Str(Pj.Get(b, "BindingName"));
            _rows.Add(new Row { Label = string.IsNullOrEmpty(label) ? guid : label, IsHeader = true });
            foreach (var t in Pj.List(b, "Tracks"))
                if (t is Dictionary<string, object?> td) AddTrack(td, 1, names);
        }
    }

    private void AddTrack(Dictionary<string, object?> trackRef, int indent, Dictionary<string, string> names)
    {
        var cls = Pj.Str(Pj.Get(trackRef, "$class")).Replace("MovieScene", "").Replace("Track", "");
        var props = Pj.Obj(trackRef, "$props");
        var prop = Pj.Str(Pj.Get(props, "PropertyBinding", "PropertyName"));
        if (string.IsNullOrEmpty(prop)) prop = Pj.Str(Pj.Get(props, "PropertyName"));
        var track = new Row { Label = string.IsNullOrEmpty(prop) ? cls : $"{cls}: {prop}", Indent = indent };
        _rows.Add(track);

        var channelRows = new Dictionary<string, Row>(StringComparer.Ordinal);
        foreach (var s in Pj.List(props, "Sections"))
        {
            var sp = Pj.Obj(s, "$props");
            var range = Pj.Obj(sp, "SectionRange", "Value") ?? Pj.Obj(sp, "SectionRange");
            var lo = Pj.Get(range, "LowerBound");
            var hi = Pj.Get(range, "UpperBound");
            var open = Pj.EnumValue(Pj.Get(lo, "Type")) == "Open" || Pj.EnumValue(Pj.Get(hi, "Type")) == "Open";
            var st = Pj.EnumValue(Pj.Get(lo, "Type")) == "Open" ? _start : (int) Pj.Num(Pj.Get(lo, "Value", "Value"));
            var en = Pj.EnumValue(Pj.Get(hi, "Type")) == "Open" ? _end : (int) Pj.Num(Pj.Get(hi, "Value", "Value"));
            var camera = Pj.Str(Pj.Get(sp, "CameraBindingID", "Guid"));
            if (!string.IsNullOrEmpty(camera) && names.TryGetValue(camera, out var camName)) track.Label = $"Camera Cuts ({camName})";
            track.Sections.Add((st, en, open));
            if (sp is null) continue;
            foreach (var (key, val) in sp)
                CollectChannels(key, val, indent + 1, channelRows);
        }
        foreach (var r in channelRows.Values)
        {
            r.Sections = track.Sections;
            _rows.Add(r);
        }
    }

    private static void CollectChannels(string label, object? v, int indent, Dictionary<string, Row> rows)
    {
        if (v is Dictionary<string, object?> d)
        {
            if (d.ContainsKey("$ref")) return;
            if (d.TryGetValue("Times", out var times) && d.TryGetValue("Values", out var values) && times is List<object?> tl && values is List<object?> vl)
            {
                if (!rows.TryGetValue(label, out var row))
                    rows[label] = row = new Row { Label = label, Indent = indent };
                for (var i = 0; i < tl.Count && i < vl.Count; i++)
                {
                    var frame = (int) Pj.Num(Pj.Get(tl[i], "Value"), Pj.Num(tl[i]));
                    var value = vl[i] is Dictionary<string, object?> vd ? Pj.Num(Pj.Get(vd, "Value")) : Pj.Num(vl[i]);
                    row.Keys.Add(frame);
                    row.Curve.Add((frame, value));
                }
                return;
            }
            foreach (var (k, val) in d)
                CollectChannels($"{label}.{k}", val, indent, rows);
        }
        else if (v is List<object?> l)
        {
            for (var i = 0; i < l.Count; i++)
            {
                var name = Pj.Str(Pj.Get(l[i], "ParameterName"));
                CollectChannels(string.IsNullOrEmpty(name) ? $"{label}[{i}]" : $"{label}.{name}", l[i], indent, rows);
            }
        }
    }

    private float Seconds(float ticks) => ticks * _tickDen / (float) Math.Max(1, _tickNum);
    private int DisplayFrame(float ticks) => (int) MathF.Floor(Seconds(ticks) * _dispNum / _dispDen);

    private static float Evaluate(List<(int Frame, float Value)> curve, float t)
    {
        if (curve.Count == 0) return 0f;
        if (t <= curve[0].Frame) return curve[0].Value;
        for (var i = 1; i < curve.Count; i++)
        {
            if (t <= curve[i].Frame)
            {
                var a = curve[i - 1];
                var b = curve[i];
                var f = (t - a.Frame) / MathF.Max(1f, b.Frame - a.Frame);
                return a.Value + (b.Value - a.Value) * f;
            }
        }
        return curve[^1].Value;
    }

    public void Draw()
    {
        if (_error is not null)
        {
            ImGui.TextColored(new Vector4(1f, 0.5f, 0.3f, 1f), _error);
            return;
        }
        ImGui.Text($"Playback {DisplayFrame(_start)} - {DisplayFrame(_end)} ({Seconds(_end - _start):F2}s)   Display {_dispNum}/{_dispDen} fps   Tick {_tickNum}/{_tickDen}");
        ImGui.SetNextItemWidth(-220);
        ImGui.SliderFloat("##SeqPlayhead", ref _playhead, _start, _end, $"Frame {DisplayFrame(_playhead)}  ({Seconds(_playhead - _start):F2}s)");
        ImGui.SameLine();
        ImGui.SetNextItemWidth(140);
        ImGui.SliderFloat("Zoom##SeqZoom", ref _zoom, 1f, 20f, "%.1fx");

        var avail = ImGui.GetContentRegionAvail();
        const float rowH = 20f;
        var labelW = Math.Clamp(avail.X * 0.32f, 220f, 420f);
        ImGui.BeginChild("##SeqRows", avail, ImGuiChildFlags.Borders, ImGuiWindowFlags.HorizontalScrollbar);
        var dl = ImGui.GetWindowDrawList();
        var origin = ImGui.GetCursorScreenPos();
        var timelineW = MathF.Max(100f, (avail.X - labelW - 20f) * _zoom);
        float X(float ticks) => origin.X + labelW + (ticks - _start) / MathF.Max(1f, _end - _start) * timelineW;

        for (var i = 0; i < _rows.Count; i++)
        {
            var row = _rows[i];
            var y = origin.Y + i * rowH;
            if (row.IsHeader)
                dl.AddRectFilled(new Vector2(origin.X, y), new Vector2(origin.X + labelW + timelineW, y + rowH), ImGui.GetColorU32(new Vector4(0.18f, 0.18f, 0.2f, 1f)));
            var text = new string(' ', row.Indent * 3) + row.Label;
            if (row.Curve.Count > 0)
                text += $" = {Evaluate(row.Curve, _playhead):0.###}";
            dl.AddText(new Vector2(origin.X + 4, y + 3), ImGui.GetColorU32(row.IsHeader ? new Vector4(0.95f, 0.95f, 0.95f, 1f) : new Vector4(0.75f, 0.77f, 0.8f, 1f)), text);
            foreach (var (st, en, open) in row.Sections)
            {
                var col = row.Indent == 0 || row.Keys.Count == 0 ? new Vector4(0.25f, 0.42f, 0.62f, 0.9f) : new Vector4(0.25f, 0.42f, 0.62f, 0.35f);
                if (open) col = new Vector4(0.35f, 0.35f, 0.42f, 0.6f);
                dl.AddRectFilled(new Vector2(X(st), y + 2), new Vector2(X(en), y + rowH - 2), ImGui.GetColorU32(col), 3f);
            }
            foreach (var k in row.Keys)
            {
                var kx = X(k);
                var cy = y + rowH * 0.5f;
                dl.AddQuadFilled(new Vector2(kx, cy - 5), new Vector2(kx + 5, cy), new Vector2(kx, cy + 5), new Vector2(kx - 5, cy), ImGui.GetColorU32(new Vector4(0.92f, 0.92f, 0.92f, 1f)));
            }
        }
        var px = X(_playhead);
        dl.AddLine(new Vector2(px, origin.Y), new Vector2(px, origin.Y + _rows.Count * rowH), ImGui.GetColorU32(new Vector4(0.93f, 0.25f, 0.2f, 1f)), 1.5f);
        ImGui.Dummy(new Vector2(labelW + timelineW, _rows.Count * rowH + 4));
        ImGui.EndChild();
    }
}
