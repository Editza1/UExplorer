using CUE4Parse.UE4.Assets.Exports.Nanite;
using CUE4Parse.UE4.Assets.Objects;
using CUE4Parse.UE4.Assets.Readers;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.Engine;
using CUE4Parse.UE4.Readers;
using CUE4Parse.UE4.Versions;
using Newtonsoft.Json;

namespace CUE4Parse.UE4.Assets.Exports.StaticMesh;

[JsonConverter(typeof(FStaticMeshRenderDataConverter))]
public class FStaticMeshRenderData
{
    protected const int MAX_STATIC_UV_SETS_UE4 = 8;
    protected const int MAX_STATIC_LODS_UE4 = 8;

    public FStaticMeshLODResources[]? LODs;
    public FNaniteResources? NaniteResources;
    public FBoxSphereBounds? Bounds;
    public bool bLODsShareStaticLighting;
    public float[] ScreenSize = [];

    public FStaticMeshRenderData() { }

    public FStaticMeshRenderData(FAssetArchive Ar)
    {
        if (Ar.Versions["StaticMesh.KeepMobileMinLODSettingOnDesktop"])
            _ = Ar.Read<int>(); // minMobileLODIdx

        if (Ar.Game == GAME_TonyHawkProSkater34 && !Ar.ReadBoolean()) return;

        Ar.Position += Ar.Game switch
        {
            GAME_HYENAS => 1,
            GAME_DuneAwakening or GAME_Squad => 4,
            GAME_DaysGone => Ar.Read<int>() * 4 + 4,
            _ => 0
        };

        if (Ar.Game is GAME_Undawn or GAME_PUBGLite)
        {
            var size = Ar.Read<int>();
            LODs = new FStaticMeshLODResources[size];
            for (var i = 0; i < size; i++)
            {
                var savedPos = Ar.Position;
                var bulkData = new FByteBulkData(Ar);
                if (bulkData.Header.ElementCount > 0 && bulkData.Data != null && bulkData.Data.Length > 0)
                {
                    using var tempAr = new FByteArchive("StaticMeshLODResources", bulkData.Data, Ar.Versions);
                    LODs[i] = new FStaticMeshLODResources(tempAr);
                }
                else
                {
                    Ar.Position = savedPos;
                    LODs[i] = new FStaticMeshLODResources(Ar);
                }
            }
        }
        else
        {
            LODs = Ar.ReadArray(() => new FStaticMeshLODResources(Ar));
            if (Ar.Game < GAME_UE4_0) return;
        }

        // In Fortnite S8, engine is 4.22, but has static mesh from 4.23.
        // Comment this check out to fix.
        if (Ar.Game >= GAME_UE4_23)
        {
            var numInlinedLODs = Ar.Read<byte>();
        }

        var pre50FloatTail = false;
        if (Ar.Game >= GAME_UE5_0)
        {
            NaniteResources = new FNaniteResources(Ar);

            if (Ar.Game >= GAME_UE5_5)
            {
                var bHasRayTracingProxy = Ar.ReadBoolean();
                if (bHasRayTracingProxy)
                {
                    _ = new FStaticMeshRayTracingProxy(Ar); // RayTracingProxy
                }
            }

            pre50FloatTail = TryAlignPre50NaniteTail(Ar);
        }

        using var floatRealScope = pre50FloatTail ? FArchive.BeginForceFloatReal() : null;
        if (Ar.Game >= GAME_UE5_0)
        {
            SerializeInlineDataRepresentations(Ar);
        }

        if (Ar.Game is GAME_HonorofKingsWorld &&
            LODs.Any(x => x.Sections.Length > 0 && x.Sections[0] is { CustomData: 1 }))
        {
            Ar.SkipMultipleFixedArrays(Ar.Read<int>(), 41);
        }

        if (Ar.Ver >= EUnrealEngineObjectUE4Version.RENAME_CROUCHMOVESCHARACTERDOWN)
        {
            var stripped = false;
            if (Ar.Ver >= EUnrealEngineObjectUE4Version.RENAME_WIDGET_VISIBILITY)
            {
                var stripDataFlags = new FStripDataFlags(Ar);
                stripped = stripDataFlags.IsAudioVisualDataStripped();
                if (Ar.Game >= GAME_UE4_21)
                {
                    stripped |= stripDataFlags.IsClassDataStripped(0x01);
                }
            }

            if (!stripped)
            {
                for (var i = 0; i < LODs.Length; i++)
                {
                    var bValid = Ar.ReadBoolean();
                    if (bValid)
                    {
                        if (Ar.Game is >= GAME_UE5_0 or GAME_TerminullBrigade or GAME_WutheringWaves)
                        {
                            _ = new FDistanceFieldVolumeData5(Ar);
                        }
                        else
                        {
                            _ = new FDistanceFieldVolumeData(Ar);
                        }
                    }

                    if (Ar.Game is GAME_TheFinals or GAME_TheFinalsTencent or GAME_ArcRaiders)
                        _ = Ar.ReadArray(() => new FDistanceFieldVolumeData5(Ar));
                }
            }
        }

        if (Ar.Game is GAME_ArenaBreakoutInfinite)
        {
            var flags = new FStripDataFlags(Ar);
            if (Ar.ReadBoolean())
            {
                _ = new FBox(Ar);
                Ar.Position += 4+3*56;
                Ar.SkipFixedArray(1); // SDF array??
                for (var i = 0; i < LODs.Length; i++)
                {
                    var idk2 = Ar.Read<int>(); // some flags
                    if (idk2 != 0) _ = new FByteBulkData(Ar);
                }
            }
        }

        Bounds = new FBoxSphereBounds(Ar);
        foreach (var lod in LODs)
        {
            lod.PositionVertexBuffer?.ApplyBounds(Bounds);
        }

        if (Ar.Versions["StaticMesh.HasLODsShareStaticLighting"])
        {
            if (Ar.Game is >= GAME_UE5_6 or GAME_GrayZoneWarfare or GAME_HighOnLife2 or GAME_Gothic1Remake or GAME_TheBloodofDawnwalker)
            {
                var bRenderDataFlags = Ar.Read<byte>();
                bLODsShareStaticLighting = (bRenderDataFlags & 1) != 0;
            }
            else
            {
                bLODsShareStaticLighting = Ar.ReadBoolean();
            }
        }

        if (Ar.Game < GAME_UE4_14)
            _ = Ar.ReadBoolean();

        if (FRenderingObjectVersion.Get(Ar) < FRenderingObjectVersion.Type.TextureStreamingMeshUVChannelData)
        {
            var uvsets = Ar.Game is not GAME_Abzu ? MAX_STATIC_UV_SETS_UE4 : 4;
            Ar.Position += 4 * uvsets; // StreamingTextureFactor for each UV set
            Ar.Position += 4; // MaxStreamingTextureFactor
        }

        if (Ar.Game is GAME_DeadzoneRogue) Ar.Position += 4;
        if (Ar.Game is GAME_InfinityNikki or GAME_RogueCompany) Ar.Position += 8;

        var screenSizeLength = Ar.Game switch
        {
            GAME_FragPunk or GAME_RocoKingdomWorld => 16,
            GAME_Stalker2 => 14,
            GAME_TheBloodofDawnwalker => 2,
            >= GAME_UE4_9 => MAX_STATIC_LODS_UE4,
            _ => 4
        };
        ScreenSize = new float[screenSizeLength];
        for (var i = 0; i < ScreenSize.Length; ++i)
        {
            if (Ar.Game >= GAME_UE4_20)
            {
                ScreenSize[i] = new FPerPlatformFloat(Ar).Value;
            }
            else
            {
                ScreenSize[i] = Ar.Read<float>();
            }

            Ar.Position += Ar.Game switch
            {
                GAME_HogwartsLegacy => 8,
                GAME_VisionsofMana or GAME_ValorantSource => 4,
                _ => 0
            };
        }

        if (Ar.Game == GAME_Borderlands3)
        {
            var count = Ar.Read<int>();
            for (var i = 0; i < count; i++)
            {
                var count2 = Ar.Read<byte>();
                Ar.Position += count2 * 12; // bool, bool, float
            }
        }

        if (Ar.Game >= GAME_UE5_4) _ = new FStripDataFlags(Ar);
    }

    // Early UE 5.0 branches (e.g. Fortnite 19.x–21.x) cook FNaniteResources without the trailing
    // NumInputMeshes and NumInputTexCoords u16 pair. Reading them consumes the card strip flags and
    // half of LOD0's bValid, shifting the float card/DF/bounds tail forward by 4 bytes.
    // Rewind 4 bytes only when the entire tail validates against decoded LOD vertex positions.
    private bool TryAlignPre50NaniteTail(FAssetArchive Ar)
    {
        if (Ar.Game != GAME_UE5_0 || LODs is null || LODs.Length is < 1 or > 8 ||
            !Ar.Versions["StaticMesh.HasLODsShareStaticLighting"])
            return false;

        var original = Ar.Position;
        if (original < 4 || original > Ar.Length - 6)
            return false;

        var accepted = false;
        try
        {
            // Standard card reader would observe flags 00 00 followed by a non-boolean int.
            if (Ar.Read<byte>() != 0 || Ar.Read<byte>() != 0) return false;
            var invalid = Ar.Read<int>();
            if (invalid is 0 or 1) return false;

            Ar.Position = original - 4;
            if (Ar.Read<byte>() != 1 || Ar.Read<byte>() != 0) return false;

            for (var i = 0; i < LODs.Length; i++)
            {
                var valid = Ar.Read<int>();
                if (valid == 0 && i != 0) continue;
                if (valid != 1) return false;

                var min = new float[3];
                var max = new float[3];
                for (var k = 0; k < 3; k++) min[k] = Ar.Read<float>();
                for (var k = 0; k < 3; k++) max[k] = Ar.Read<float>();
                for (var k = 0; k < 3; k++)
                    if (!float.IsFinite(min[k]) || !float.IsFinite(max[k]) || min[k] > max[k] || MathF.Abs(min[k]) > 1e7f || MathF.Abs(max[k]) > 1e7f)
                        return false;
                if (Ar.Read<byte>() != 1) return false;

                var maxLod = Ar.Read<int>();
                var cards = Ar.Read<int>();
                if (maxLod is < 0 or > 8 || cards is < 0 or > 65536 || 62L * cards > Ar.Length - Ar.Position)
                    return false;
                for (var c = 0; c < cards; c++)
                {
                    for (var k = 0; k < 15; k++)
                    {
                        var f = Ar.Read<float>();
                        if (!float.IsFinite(f) || MathF.Abs(f) > 1e7f || (k >= 12 && f < 0))
                            return false;
                    }
                    if (Ar.Read<byte>() > 8 || Ar.Read<byte>() > 5)
                        return false;
                }
            }

            if (Ar.Read<byte>() != 1 || Ar.Read<byte>() != 0) return false;
            for (var i = 0; i < LODs.Length; i++)
            {
                var valid = Ar.Read<int>();
                if (valid == 0) continue;
                if (valid != 1) return false;

                var dfMin = new float[3];
                var dfMax = new float[3];
                for (var k = 0; k < 3; k++) dfMin[k] = Ar.Read<float>();
                for (var k = 0; k < 3; k++) dfMax[k] = Ar.Read<float>();
                for (var k = 0; k < 3; k++)
                    if (!float.IsFinite(dfMin[k]) || !float.IsFinite(dfMax[k]) || dfMin[k] > dfMax[k])
                        return false;
                if (Ar.Read<byte>() > 1) return false;
                var twoSided = Ar.Read<int>();
                if (twoSided is not (0 or 1)) return false;

                long requiredBulk = 0;
                for (var mip = 0; mip < 3; mip++)
                {
                    for (var k = 0; k < 3; k++)
                    {
                        var dim = Ar.Read<int>();
                        if (dim is < 0 or > 4096) return false;
                    }
                    var bricks = Ar.Read<int>();
                    if (bricks is < 0 or > 16777216) return false;
                    for (var k = 0; k < 8; k++)
                        if (!float.IsFinite(Ar.Read<float>())) return false;
                    var offset = Ar.Read<uint>();
                    var size = Ar.Read<uint>();
                    if (size != 0) requiredBulk = Math.Max(requiredBulk, (long)offset + size);
                }

                var loaded = Ar.Read<int>();
                if (loaded < 0 || loaded > 67108864 || loaded > Ar.Length - Ar.Position - 20)
                    return false;
                Ar.Position += loaded;

                var flags = Ar.Read<uint>();
                var count = Ar.Read<int>();
                var disk = Ar.Read<uint>();
                var bulkOffset = Ar.Read<long>();
                if (bulkOffset < 0 || count < 0 || disk != (uint)count || requiredBulk > disk)
                    return false;
                if (flags == 0)
                {
                    if (count != 0) return false;
                }
                else if (flags != 0x10501u || count == 0)
                {
                    return false;
                }
            }

            var origin = new float[3];
            var extent = new float[3];
            for (var k = 0; k < 3; k++) origin[k] = Ar.Read<float>();
            for (var k = 0; k < 3; k++) extent[k] = Ar.Read<float>();
            var radius = Ar.Read<float>();
            if (!float.IsFinite(radius) || radius <= 0 || radius > 1e7f) return false;
            for (var k = 0; k < 3; k++)
                if (!float.IsFinite(origin[k]) || !float.IsFinite(extent[k]) || extent[k] < 0 || extent[k] > radius + 0.1f)
                    return false;

            var found = false;
            for (var lodIndex = 0; lodIndex < LODs.Length; lodIndex++)
            {
                var lod = LODs[lodIndex];
                if (lod.SkipLod || lod.PositionVertexBuffer?.Verts is null || lod.PositionVertexBuffer.Stride != 12)
                    continue;
                var simplified = lodIndex > 0;
                float Limit(float half) => half + (simplified ? Math.Clamp(half * 0.02f, 0.1f, 16f) : 0.1f);
                var xLim = Limit(extent[0]);
                var yLim = Limit(extent[1]);
                var zLim = Limit(extent[2]);
                foreach (var v in lod.PositionVertexBuffer.Verts)
                {
                    if (!float.IsFinite(v.X) || !float.IsFinite(v.Y) || !float.IsFinite(v.Z) ||
                        MathF.Abs(v.X - origin[0]) > xLim ||
                        MathF.Abs(v.Y - origin[1]) > yLim ||
                        MathF.Abs(v.Z - origin[2]) > zLim)
                        return false;
                    found = true;
                }
                if (found) break;
            }
            if (!found) return false;

            var shared = Ar.Read<int>();
            if (shared is not (0 or 1)) return false;
            var last = 1.001f;
            for (var i = 0; i < 8; i++)
            {
                if (Ar.Read<int>() != 1) return false;
                var screen = Ar.Read<float>();
                if (!float.IsFinite(screen) || screen < 0 || screen > last) return false;
                last = screen;
            }

            if (Ar.Read<int>() != 0) return false; // SpeedTree absent
            var materials = Ar.Read<int>();
            if (materials is < 1 or > 4096) return false;

            accepted = true;
            if (NaniteResources is not null)
            {
                NaniteResources.NumInputMeshes = 0;
                NaniteResources.NumInputTexCoords = 0;
            }
            Serilog.Log.Information("Aligned pre-5.0 Nanite static mesh tail for {Archive}: {Old} -> {New}", Ar.Name, original, original - 4);
            return true;
        }
        catch (Exception ex) when (ex is CUE4Parse.UE4.Exceptions.ParserException or IOException or ArgumentException or IndexOutOfRangeException or OverflowException)
        {
            return false;
        }
        finally
        {
            Ar.Position = accepted ? original - 4 : original;
        }
    }

    private void SerializeInlineDataRepresentations(FAssetArchive Ar)
    {
        // Defined class flags for possible stripping
        const byte CardRepresentationDataStripFlag = 2;

        var stripFlags = new FStripDataFlags(Ar);
        if (!stripFlags.IsAudioVisualDataStripped() && !stripFlags.IsClassDataStripped(CardRepresentationDataStripFlag))
        {
            foreach (var lod in LODs ?? [])
            {
                var bValid = Ar.ReadBoolean();
                if (bValid)
                {
                    lod.CardRepresentationData = new FCardRepresentationData(Ar);
                }
            }
        }
    }
}
