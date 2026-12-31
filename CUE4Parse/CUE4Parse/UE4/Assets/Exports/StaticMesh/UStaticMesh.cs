using CUE4Parse.GameTypes.DeadIsland2.Assets.Objects;
using CUE4Parse.GameTypes.DFHO.Assets.Objects;
using CUE4Parse.UE4.Assets.Readers;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Objects.Engine;
using CUE4Parse.UE4.Objects.UObject;
using CUE4Parse.UE4.Versions;
using Newtonsoft.Json;

namespace CUE4Parse.UE4.Assets.Exports.StaticMesh;

public class UStaticMesh : UObject
{
    public bool bCooked { get; private set; }
    public bool HasTangents { get; private set; }
    public FPackageIndex BodySetup { get; private set; }
    public FPackageIndex NavCollision { get; private set; }
    public FGuid LightingGuid { get; private set; }
    public FPackageIndex[]? Sockets { get; private set; } // UStaticMeshSocket[]
    public FStaticMeshRenderData? RenderData { get; private set; }
    public FPackageIndex?[] Materials { get; private set; } = []; // UMaterialInterface[]
    public FStaticMaterial[] StaticMaterials { get; private set; } = [];
    public int LODForCollision { get; private set; }

    public override void Deserialize(FAssetArchive Ar, long validPos)
    {
        if (Ar.Game == GAME_WorldofJadeDynasty) Ar.Position += 12;
        base.Deserialize(Ar, validPos);
        LODForCollision = GetOrDefault(nameof(LODForCollision), 0);

        var stripDataFlags = new FStripDataFlags(Ar);
        bCooked = Ar.Ver >= EUnrealEngineObjectUE4Version.STATIC_MESH_REFACTOR && Ar.ReadBoolean();
        HasTangents = Ar.Ver >= EUnrealEngineObjectUE3Version.STATICMESH_VERTEXBUFFER_MERGE;

        var bounds = new FBoxSphereBounds();
        if (!stripDataFlags.IsEditorDataStripped() && Ar.Ver < EUnrealEngineObjectUE4Version.STATIC_MESH_REFACTOR)
        {
            bounds = new FBoxSphereBounds(Ar);
        }

        if (Ar.Game == GAME_WutheringWaves && GetOrDefault<bool>("bUseStandaloneBodySetup"))
            BodySetup = GetOrDefault<FPackageIndex>("StandaloneBodySetup");
        else if (Ar.Game is GAME_GhostwireTokyo && TryGetValue(out bool bTngUseBodySetup, "bTngUseBodySetup"))
            BodySetup = new FPackageIndex();
        else
            BodySetup = new FPackageIndex(Ar);

        if (Ar.Ver < EUnrealEngineObjectUE3Version.REMOVE_STATICMESH_COLLISIONMODEL)
        {
            Ar.Position += sizeof(int); // FPackageIndex - CollisionModel
        }

        if (Ar.Versions["StaticMesh.HasNavCollision"])
            NavCollision = new FPackageIndex(Ar);

        if (Ar.Game < GAME_UE4_0)
        {
            var bShortCollisionData = Ar.Ver < EUnrealEngineObjectUE3Version.DeprecatedShortProperties || Ar.Ver > EUnrealEngineObjectUE3Version.CLEANUP_SOUNDNODEWAVE;

            if (Ar.Ver < EUnrealEngineObjectUE3Version.COMPACTKDOPSTATICMESH || Ar.Game == GAME_Dishonored)
            {
                Ar.SkipBulkArrayData(bShortCollisionData ? 24 + 4 + 4 : 24 + 4 + 8);
            }
            else
            {
                Ar.Position += 24;
                Ar.SkipBulkArrayData(6); // bound
            }

            Ar.SkipBulkArrayData(bShortCollisionData ? 8 : 16); // Collision Triangle

            var InternalVersion = Ar.Read<int>();
            var STATICMESH_VERSION_CONTENT_TAGS = 17; // Content tags were introduced in SM version 17

            if (InternalVersion >= STATICMESH_VERSION_CONTENT_TAGS && Ar.Ver < EUnrealEngineObjectUE3Version.REMOVED_LEGACY_CONTENT_TAGS)
            {
                Ar.SkipArray(Ar.SkipFName); // ContentTags
            }

            if (Ar.Ver >= EUnrealEngineObjectUE3Version.STATIC_MESH_SOURCE_DATA_COPY)
            {
                var bHaveSourceData = Ar.ReadBoolean();
                if (bHaveSourceData)
                {
                    RenderData = new FStaticMeshRenderData { LODs = [new FStaticMeshLODResources(Ar)] };
                }

                if (Ar.Ver < EUnrealEngineObjectUE3Version.STORE_MESH_OPTIMIZATION_SETTINGS)
                {
                    Ar.SkipArray<int>(); // OptimizationSettings
                }
                else
                {
                    if (Ar.Ver < EUnrealEngineObjectUE3Version.ADDED_EXTRA_MESH_OPTIMIZATION_SETTINGS)
                    {
                        Ar.SkipFixedArray(7);
                    }
                    else
                    {
                        Ar.SkipFixedArray(24);
                    }
                }

                Ar.Position += sizeof(int); // bool - bHasBeenSimplified
            }

            if (Ar.Ver >= EUnrealEngineObjectUE3Version.TAG_MESH_PROXIES)
            {
                Ar.Position += sizeof(int); // bool - bIsMeshProxy
            }

            RenderData = new FStaticMeshRenderData(Ar)
            {
                Bounds = bounds
            };

            Materials = new FPackageIndex[RenderData.LODs[0].Sections.Length];
            for (var i = 0; i < RenderData.LODs[0].Sections.Length; i++)
            {
                Materials[i] = RenderData.LODs[0].Sections[i].Material!;
            }

            Ar.Position += sizeof(int); // int - LODInfo
        }

        if (!stripDataFlags.IsEditorDataStripped())
        {
            if (Ar.Ver < EUnrealEngineObjectUE4Version.DEPRECATED_STATIC_MESH_THUMBNAIL_PROPERTIES_REMOVED)
            {
                 var dummyThumbnailAngle = new FRotator(Ar);
                 if (Ar.Ver >= EUnrealEngineObjectUE3Version.STATICMESH_THUMBNAIL_DISTANCE)
                 {
                     var dummyThumbnailDistance = Ar.Read<float>();
                 }
            }

            if (Ar.Ver >= EUnrealEngineObjectUE3Version.STATICMESH_VERSION_18 && FRenderingObjectVersion.Get(Ar) < FRenderingObjectVersion.Type.DeprecatedHighResSourceMesh && Ar.Game is not GAME_APBReloaded)
            {
                var Deprecated_HighResSourceMeshName = Ar.ReadFString();
                var Deprecated_HighResSourceMeshCRC = Ar.Read<uint>();
            }
        }

        if (Ar.Ver >= EUnrealEngineObjectUE3Version.INTEGRATED_LIGHTMASS)
        {
            LightingGuid = Ar.Read<FGuid>(); // LocalLightingGuid
        }
        else
        {
            LightingGuid = FGuid.Random();
        }

        if (Ar.Game == GAME_Dishonored)
        {
            Ar.Position = validPos;
            return; // some weird changes so just ignore
        }

        if (Ar.Ver >= EUnrealEngineObjectUE3Version.PRESERVE_SMC_VERT_COLORS && Ar.Ver < EUnrealEngineObjectUE4Version.STATIC_MESH_REFACTOR)
        {
            Ar.Position += sizeof(int); // int - VertexPositionVersionNumber
        }

        if (Ar.Ver >= EUnrealEngineObjectUE3Version.DYNAMICTEXTUREINSTANCES && Ar.Ver < EUnrealEngineObjectUE4Version.REMOVE_CACHED_STATIC_MESH_STREAMING_FACTORS)
        {
            Ar.SkipArray<float>(); // CachedStreamingTextureFactors
        }

        if (!stripDataFlags.IsEditorDataStripped() && Ar.Ver >= EUnrealEngineObjectUE3Version.KEEP_STATIC_MESH_DEGENERATES && Ar.Ver < EUnrealEngineObjectUE4Version.STATIC_MESH_REFACTOR)
        {
            Ar.Position += sizeof(int); // bool - bRemoveDegenerates
        }

        if (Ar.Ver >= EUnrealEngineObjectUE3Version.INSTANCED_STATIC_MESH_PER_LOD_STATIC_LIGHTING && Ar.Game < GAME_UE4_0)
        {
            Ar.Position += sizeof(int); // bool - bPerLODStaticLightingForInstancing
            Ar.Position += sizeof(int); // int - ConsolePreallocateInstanceCount
        }

        if (Ar.Ver > EUnrealEngineObjectUE4Version.STATIC_MESH_SOCKETS)
        {
            Sockets = Ar.ReadArray(() => new FPackageIndex(Ar));
        }

        if (!Ar.IsFilterEditorOnly || Ar.Game < GAME_UE4_0)
        {
            Ar.Position = validPos;
            return; // so it doesn't throw
        }

        // https://github.com/EpicGames/UnrealEngine/blob/ue5-main/Engine/Source/Runtime/Engine/Private/StaticMesh.cpp#L6701
        ReadRenderTailWithLayouts(Ar, validPos);
    }

    private static int _layoutHint;
    private static readonly (string Name, bool VisibleInRayTracing, bool RayTracingGeometry, bool SectionForceOpaque)[] MeshLayouts =
    [
        ("stock", true, true, true),
        ("no-visible-in-ray-tracing", false, true, true),
        ("no-visible-in-ray-tracing,no-ray-tracing-geometry", false, false, true),
        ("no-ray-tracing-geometry", true, false, true),
        ("no-force-opaque,no-visible-in-ray-tracing", false, true, false),
        ("no-force-opaque,no-visible-in-ray-tracing,no-ray-tracing-geometry", false, false, false),
        ("no-force-opaque", true, true, false),
        ("no-force-opaque,no-ray-tracing-geometry", true, false, false),
    ];

    private void ReadRenderTailWithLayouts(FAssetArchive Ar, long validPos)
    {
        var probe = bCooked && Ar.Game is >= GAME_UE4_25 and < GAME_UE5_0;
        var tailStart = Ar.Position;
        if (!probe)
        {
            if (!bCooked || Ar.Game < GAME_UE4_25)
            {
                ReadRenderTail(Ar, validPos);
                return;
            }
            try
            {
                ReadRenderTail(Ar, validPos);
                if (RenderData?.LODs is not { Length: 0 }) return;
            }
            catch (Exception ex) when (IsLayoutFailure(ex))
            {
                var failedAt = Ar.Position;
                if (TryOtherMinLodLayout(Ar, validPos, tailStart)) return;
                Ar.Position = failedAt;
                throw;
            }
            if (TryOtherMinLodLayout(Ar, validPos, tailStart)) return;
            Ar.Position = tailStart;
            ReadRenderTail(Ar, validPos);
            return;
        }

        var original = Ar.Versions;
        var hint = Math.Clamp(Volatile.Read(ref _layoutHint), 0, MeshLayouts.Length - 1);
        var order = new List<int> { hint };
        for (var i = 0; i < MeshLayouts.Length; i++)
            if (i != hint) order.Add(i);

        // Early UE 4.25 (e.g. Fortnite 12.41) predates RawIndexBuffer.HasShouldExpandTo32Bit.
        const int early425 = -1;
        if (Ar.Game == GAME_UE4_25 && original["RawIndexBuffer.HasShouldExpandTo32Bit"])
            order.Insert(1, early425);

        Exception? firstError = null;
        var parsedButUnverified = -1;
        foreach (var index in order)
        {
            var layout = index == early425
                ? (Name: "early-4.25", VisibleInRayTracing: false, RayTracingGeometry: false, SectionForceOpaque: false)
                : MeshLayouts[index];
            Ar.Position = tailStart;
            RenderData = null;
            StaticMaterials = [];
            Materials = [];
            var versions = index == 0 ? original : (CUE4Parse.UE4.Versions.VersionContainer)original.Clone();
            if (index != 0)
            {
                foreach (var (key, value) in original.Options) versions.Options[key] = value;
                versions.Options["StaticMesh.HasVisibleInRayTracing"] = layout.VisibleInRayTracing;
                versions.Options["StaticMesh.HasRayTracingGeometry"] = layout.RayTracingGeometry;
                versions.Options["StaticMesh.HasSectionForceOpaque"] = layout.SectionForceOpaque;
                if (index == early425) versions.Options["RawIndexBuffer.HasShouldExpandTo32Bit"] = false;
            }
            Ar.Versions = versions;
            try
            {
                ReadRenderTail(Ar, validPos);
                if (LayoutLooksValid(Ar, validPos) && (index != early425 || CheckIndexRanges()))
                {
                    if (index != early425) Volatile.Write(ref _layoutHint, index);
                    return;
                }
                if (index != early425 && parsedButUnverified < 0) parsedButUnverified = index;
                firstError ??= new CUE4Parse.UE4.Exceptions.ParserException(Ar, $"Static mesh layout '{layout.Name}' parsed but geometry is inconsistent");
            }
            catch (Exception ex) when (IsLayoutFailure(ex))
            {
                firstError ??= ex;
            }
            finally
            {
                Ar.Versions = original;
            }
        }

        if (parsedButUnverified >= 0)
        {
            var layout = MeshLayouts[parsedButUnverified];
            Ar.Position = tailStart;
            var versions = parsedButUnverified == 0 ? original : (CUE4Parse.UE4.Versions.VersionContainer)original.Clone();
            if (parsedButUnverified != 0)
            {
                foreach (var (key, value) in original.Options) versions.Options[key] = value;
                versions.Options["StaticMesh.HasVisibleInRayTracing"] = layout.VisibleInRayTracing;
                versions.Options["StaticMesh.HasRayTracingGeometry"] = layout.RayTracingGeometry;
                versions.Options["StaticMesh.HasSectionForceOpaque"] = layout.SectionForceOpaque;
            }
            Ar.Versions = versions;
            try { ReadRenderTail(Ar, validPos); return; }
            finally { Ar.Versions = original; }
        }

        if (TryOtherMinLodLayout(Ar, validPos, tailStart)) return;

        Ar.Position = tailStart;
        RenderData = null;
        if (firstError is not null) System.Runtime.ExceptionServices.ExceptionDispatchInfo.Capture(firstError).Throw();
        throw new CUE4Parse.UE4.Exceptions.ParserException(Ar, "No static mesh layout matched");
    }

    private static bool IsLayoutFailure(Exception ex) =>
        ex is CUE4Parse.UE4.Exceptions.ParserException or InvalidDataException or EndOfStreamException
            or ArgumentException or OverflowException or IndexOutOfRangeException or OutOfMemoryException;

    private bool TryOtherMinLodLayout(FAssetArchive Ar, long validPos, long tailStart)
    {
        const string minLodOption = "StaticMesh.KeepMobileMinLODSettingOnDesktop";
        var original = Ar.Versions;
        var (render, statics, materials) = (RenderData, StaticMaterials, Materials);
        var versions = (CUE4Parse.UE4.Versions.VersionContainer)original.Clone();
        foreach (var (key, value) in original.Options) versions.Options[key] = value;
        versions.Options[minLodOption] = !original[minLodOption];
        var accepted = false;
        try
        {
            Ar.Position = tailStart;
            RenderData = null;
            StaticMaterials = [];
            Materials = [];
            Ar.Versions = versions;
            ReadRenderTail(Ar, validPos);
            accepted = LayoutLooksValid(Ar, validPos);
        }
        catch (Exception ex) when (IsLayoutFailure(ex)) { }
        finally
        {
            Ar.Versions = original;
            if (!accepted) (RenderData, StaticMaterials, Materials) = (render, statics, materials);
        }
        return accepted;
    }

    private bool CheckIndexRanges()
    {
        foreach (var lod in RenderData!.LODs!)
        {
            if (lod.SkipLod) continue;
            if (lod.Sections.Length == 0 || lod.PositionVertexBuffer?.Verts is null ||
                lod.VertexBuffer?.NumVertices != lod.PositionVertexBuffer.NumVertices)
                return false;
            var buffer = lod.IndexBuffer!.Buffer!;
            long covered = 0;
            foreach (var section in lod.Sections)
            {
                var end = section.FirstIndex + 3 * section.NumTriangles;
                covered += 3L * section.NumTriangles;
                if (covered > buffer.Length) return false;
                for (var i = section.FirstIndex; i < end; i++)
                    if (buffer[i] < section.MinVertexIndex || buffer[i] > section.MaxVertexIndex) return false;
            }
            if (covered != buffer.Length) return false;
        }
        return true;
    }

    private bool LayoutLooksValid(FAssetArchive Ar, long validPos)
    {
        if (Ar.Position > validPos || Ar.Position > Ar.Length) return false;
        var lods = RenderData?.LODs;
        if (lods is null || lods.Length is 0 or > 16) return false;
        var anyGeometry = false;
        foreach (var lod in lods)
        {
            if (lod.SkipLod) continue;
            var vertices = lod.PositionVertexBuffer?.NumVertices ?? 0;
            var indices = lod.IndexBuffer?.Buffer?.Length ?? 0;
            if (vertices <= 0 || indices <= 0 || indices % 3 != 0) return false;
            foreach (var section in lod.Sections)
            {
                if (section.FirstIndex < 0 || section.NumTriangles < 0) return false;
                if ((long)section.FirstIndex + (long)section.NumTriangles * 3 > indices) return false;
                if (section.NumTriangles > 0 && (section.MinVertexIndex < 0 || section.MaxVertexIndex >= vertices || section.MinVertexIndex > section.MaxVertexIndex))
                    return false;
            }
            anyGeometry = true;
        }
        return anyGeometry;
    }

    private void ReadRenderTail(FAssetArchive Ar, long validPos)
    {
        if (bCooked)
        {
            RenderData = Ar.Game switch
            {
                GAME_DeadIsland2 => new FDeadIsland2StaticMeshRenderData(Ar),
                GAME_DeltaForce => new FDeltaForceStaticMeshRenderData(Ar),
                GAME_GameForPeace => new GFPStaticMeshRenderData(Ar, GetOrDefault<bool>("bIsStreamable")),
                GAME_WeHappyFew => new GFPStaticMeshRenderData(Ar, true),
                _ => new FStaticMeshRenderData(Ar)
            };
        }

        if (Ar.Game == GAME_WutheringWaves && GetOrDefault<bool>("bUseKuroLODDistance") && Ar.ReadBoolean())
        {
            Ar.Position += 64; // 8 per-platform floats
        }

        if (Ar.Game is GAME_RocoKingdomWorld or GAME_SilverPalace) Ar.Position += 4;

        if (bCooked && Ar.Game is >= GAME_UE4_20 and < GAME_UE5_0 && Ar.Game != GAME_DreamStar) // DS removed this for some reason
        {
            var bHasOccluderData = Ar.ReadBoolean();
            if (bHasOccluderData)
            {
                switch (Ar.Game)
                {
                    case GAME_CrystalOfAtlan:
                    case GAME_FragPunk:
                    case GAME_GangstarMirageCity:
                    case GAME_RocoKingdomWorld:
                        if (Ar.Game is GAME_FragPunk && !Ar.ReadBoolean()) break;
                        Ar.SkipMultipleBulkArrayData(3);
                        break;
                    case GAME_Farlight84:
                    {
                        Ar.SkipMultipleBulkArrayData(2);
                        var count = Ar.Read<int>();
                        for (var i = 0; i < count; i++)
                            Ar.SkipMultipleBulkArrayData(2);
                        break;
                    }
                    case GAME_NeedForSpeedMobile:
                        Ar.SkipMultipleBulkArrayData(3);
                        Ar.Position += 4;
                        var count1 = Ar.Read<int>();
                        for (var i = 0; i < count1; i++)
                        {
                            Ar.Position += 4;
                            Ar.SkipMultipleFixedArrays(2, 4);
                        }
                        break;
                    case GAME_HonorofKingsWorld:
                        Ar.SkipBulkArrayData();
                        break;
                    case GAME_ArenaBreakoutMobile:
                    case GAME_ValorantSource:
                        Ar.SkipMultipleBulkArrayData(2);
                        break;
                    default:
                        Ar.SkipFixedArray(12); // Vertices
                        Ar.SkipFixedArray(2); // Indices
                        break;
                }
            }
        }

        switch (Ar.Game)
        {
            case GAME_FateTrigger or GAME_GhostsofTabor or GAME_Aion2 or GAME_Bringer:
                Ar.Position += 4;
                break;
            case GAME_TheFinals or GAME_TheFinalsTencent or GAME_ArcRaiders when Ar.ReadBoolean():
                Ar.SkipMultipleBulkArrayData(5);
                break;
            case GAME_ValorantSource when Ar.ReadBoolean():
                var count = Ar.Read<int>();
                for (var i = 0; i < count; i++)
                {
                    Ar.Position += 64;
                    Ar.SkipFixedArray(16);
                }
                Ar.SkipFixedArray(12);
                break;
            case GAME_PUBGLite when Ar.ReadBoolean():
                Ar.SkipMultipleBulkArrayData(2);
                break;
        }

        // (Ar.Ver >= EUnrealEngineObjectUE4Version.SPEEDTREE_STATICMESH), but we check UE version for Materials
        if (Ar.Game >= GAME_UE4_14)
        {
            var bHasSpeedTreeWind = Ar.ReadBoolean();
            if (bHasSpeedTreeWind)
            {
                Ar.Position = validPos;
                // return;
            }

            if (FEditorObjectVersion.Get(Ar) >= FEditorObjectVersion.Type.RefactorMeshEditorMaterials)
            {
                if (Ar.Game is GAME_MonsterHunterOutlanders && !bHasSpeedTreeWind) Ar.Position += 4;
                // UE4.14+ - "Materials" are deprecated, added StaticMaterials
                StaticMaterials = bHasSpeedTreeWind ? GetOrDefault("StaticMaterials", Array.Empty<FStaticMaterial>()) : Ar.ReadArray(() => new FStaticMaterial(Ar));
            }
        }
        else if (TryGetValue(out FPackageIndex[] materials, "Materials"))
        {
            StaticMaterials = new FStaticMaterial[materials.Length];
            for (var i = 0; i < materials.Length; i++)
            {
                StaticMaterials[i] = new FStaticMaterial(materials[i]);
            }
        }

        if (Ar.Game is GAME_TamasShadowveil)
            StaticMaterials = Ar.ReadArray(() => new FStaticMaterial(Ar));

        Materials = new FPackageIndex?[StaticMaterials.Length];
        for (var i = 0; i < Materials.Length; i++)
        {
            Materials[i] = StaticMaterials[i].MaterialInterface;
        }

        if (Ar.Game is GAME_GangstarMirageCity)
        {
            var idk = Ar.Read<int>();
            Ar.SkipMultipleFixedArrays([4, 28, 4, 4, 2]);
        }

        Ar.Position += Ar.Game switch
        {
            GAME_OutlastTrials => 1,
            GAME_Farlight84 or GAME_DuneAwakening => 4,
            GAME_DaysGone => Ar.Read<int>() * 4 + 4,
            GAME_GangstarMirageCity => 20,
            _ => 0
        };
    }

    protected internal override void WriteJson(JsonWriter writer, JsonSerializer serializer)
    {
        base.WriteJson(writer, serializer);

        writer.WritePropertyName("BodySetup");
        serializer.Serialize(writer, BodySetup);

        writer.WritePropertyName("NavCollision");
        serializer.Serialize(writer, NavCollision);

        writer.WritePropertyName("LightingGuid");
        serializer.Serialize(writer, LightingGuid);

        writer.WritePropertyName("RenderData");
        serializer.Serialize(writer, RenderData);
    }
}
