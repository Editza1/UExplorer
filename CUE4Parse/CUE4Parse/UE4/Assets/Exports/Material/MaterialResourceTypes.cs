using System.Runtime.InteropServices;
using CUE4Parse.UE4.Assets.Exports.Niagara.NiagaraShader;
using CUE4Parse.UE4.Objects.Core.Compression;
using CUE4Parse.UE4.Objects.Core.Math;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Objects.RenderCore;
using CUE4Parse.UE4.Objects.UObject;
using CUE4Parse.UE4.Readers;
using CUE4Parse.UE4.Shaders;
using CUE4Parse.UE4.Versions;
using CUE4Parse.Utils;
using Newtonsoft.Json;
using Newtonsoft.Json.Converters;

namespace CUE4Parse.UE4.Assets.Exports.Material;

public class FMaterialResource : FMaterial;

public class FMaterial
{
    public FMaterialShaderMap? LoadedShaderMap;

    public void DeserializeInlineShaderMap(FMaterialResourceProxyReader Ar)
    {
        var bCooked = Ar.Ver > EUnrealEngineObjectUE4Version.INLINE_SHADERS && Ar.ReadBoolean();
        if (!bCooked)
            return;

        var bValid = Ar.ReadBoolean();
        if (bValid)
        {
            LoadedShaderMap = new FMaterialShaderMap();
            if (FLegacyMaterialShaderMap.TryRead(Ar, Ar.Position - 2 * sizeof(int)) is { } legacy)
            {
                LoadedShaderMap.UseLegacy(legacy);
                return;
            }
            LoadedShaderMap.Deserialize(Ar);

            if (Ar.Game == GAME_Stalker2)
                Ar.Position += 8;
        }
        else
        {
            Log.Warning("Loading a material resource '{0}' with an invalid ShaderMap!", Ar.Name);
        }
    }
}

public class FGlobalShaderCache
{
    public FGlobalShaderMap[] LoadedShaderMaps;

    public FGlobalShaderCache(FArchive Ar)
    {
        var numLoadedResources = Ar.Read<int>();
        var resourceAr = new FMaterialResourceProxyReader(Ar, false);
        LoadedShaderMaps = new FGlobalShaderMap[numLoadedResources];
        if (numLoadedResources > 0)
        {
            for (var resourceIndex = 0; resourceIndex < numLoadedResources; ++resourceIndex)
            {
                LoadedShaderMaps[resourceIndex] = new FGlobalShaderMap();
                LoadedShaderMaps[resourceIndex].Deserialize(resourceAr);
            }
        }
    }
}

public abstract class FShaderMapBase
{
    public FShaderMapContent Content;
    public FPointerTableBase PointerTable;
    public FSHAHash? ResourceHash;
    public FShaderMapResourceCode? Code;
    [JsonProperty(NullValueHandling = NullValueHandling.Ignore)]
    public FResolvedSharedShaderMapCode? ResolvedSharedCode;
    [JsonProperty(NullValueHandling = NullValueHandling.Ignore)]
    public string? SharedCodeResolutionError;
    public EShaderPlatform ShaderPlatform;
    public FMemoryImageResult FrozenArchive;
    /// <summary>Set when the frozen content could not be parsed (Content is then partially filled).</summary>
    public string? ContentError;
    /// <summary>When set, the frozen bytes of shader maps whose content failed to parse are written here.</summary>
    public static string? DumpFailedContentDirectory { get; set; }
    private static bool _contentErrorLogged;

    public void Deserialize(FMaterialResourceProxyReader Ar)
    {
        FrozenArchive = new FMemoryImageResult();
        FrozenArchive.LoadFromArchive(Ar, PointerTable);

        // The frozen content is a separate memory image, so a layout mismatch in it (common on custom engine forks)
        // must not abort the outer archive: the shader platform and the shared-code ResourceHash come after it.
        ParseContent(Ar);

        DeserializeShaderCode(Ar, Ar.bUseNewFormat);
    }

    internal void DeserializeWithFormatOverride(FMaterialResourceProxyReader Ar, bool useNewFormat, bool hasLayoutParamsInResult)
    {
        FrozenArchive = new FMemoryImageResult();
        FrozenArchive.LoadFromArchive(Ar, PointerTable, useNewFormat, useNewFormat, hasLayoutParamsInResult);

        ParseContent(Ar);

        DeserializeShaderCode(Ar, useNewFormat);
    }

    internal void DeserializeShaderCode(FMaterialResourceProxyReader Ar, bool useNewFormat)
    {
        var bShareCode = Ar.ReadBoolean();
        if (useNewFormat)
        {
            if (Ar.Game >= GAME_UE5_2)
            {
                var shaderPlatform = Ar.ReadFString();
                Enum.TryParse("SP_" + shaderPlatform, out ShaderPlatform);
            }
            else
            {
                ShaderPlatform = Ar.Read<EShaderPlatform>();
            }
        }

        if (bShareCode)
        {
            ResourceHash = new FSHAHash(Ar, Ar.Game >= GAME_UE5_8 ? 8 : FSHAHash.SIZE);
        }
        else
        {
            Code = new FShaderMapResourceCode(Ar);
        }
    }

    private static bool DetectLegacyFrozenPtrs(EGame game, byte[] frozen)
    {
        if (game < GAME_UE5_0)
            return true;

        ReadOnlySpan<int> offsets = [0, 8, 24, 40, 56];
        foreach (var off in offsets)
        {
            if (off + 8 > frozen.Length) break;
            var raw = BitConverter.ToUInt64(frozen, off);
            if ((raw & 1) == 0) continue;
            return (raw >> 32) == 0xFFFF_FFFF;
        }
        return false;
    }

    private FMemoryImageArchive OpenFrozenArchive(FMaterialResourceProxyReader Ar)
    {
        return new FMemoryImageArchive(new FByteArchive("FShaderMapContent", FrozenArchive.FrozenObject, Ar.Versions))
        {
            Names = FrozenArchive.GetNames(FrozenArchive.FrozenObject.Length),
            PointerTable = PointerTable,
            UseLegacyFrozenPtrs = DetectLegacyFrozenPtrs(Ar.Game, FrozenArchive.FrozenObject)
        };
    }

    internal void ParseContent(FMaterialResourceProxyReader Ar)
    {
        ContentError = null;
        var key = ShaderMapLayout.MakeKey(Ar.Game, PointerTable, FrozenArchive.FrozenObject.Length, out var fingerprint);

        // 1) Try normal layout without any cached profile first so a bad cached profile never breaks parsing
        Exception? failure = null;
        FMemoryImageArchive? lastAr = null;
        try
        {
            lastAr = OpenFrozenArchive(Ar);
            Content.Deserialize(lastAr);
            Content.Validate();
            return;
        }
        catch (Exception e)
        {
            failure = e;
        }

        // 2) Search for the missing bytes / version branches automatically
        Exception? deepestFailure = failure;
        long deepestPos = lastAr?.Position ?? 0;

        var contentType = Content.GetType();
        if (ShaderMapLayout.TryFit(key, Ar.Game, fingerprint, () =>
        {
            var fresh = (FShaderMapContent) Activator.CreateInstance(contentType, true)!;
            var tryAr = OpenFrozenArchive(Ar);
            try
            {
                fresh.Deserialize(tryAr);
                fresh.Validate();
                return fresh;
            }
            catch (Exception ex)
            {
                if (tryAr.Position > deepestPos)
                {
                    deepestPos = tryAr.Position;
                    deepestFailure = ex;
                    lastAr = tryAr;
                }
                throw;
            }
        }, out var fitted) && fitted != null)
        {
            Content = fitted;
            return;
        }

        var errToReport = deepestFailure ?? failure!;
        var where = errToReport.StackTrace?.Split('\n').FirstOrDefault(l => l.Contains("CUE4Parse"))?.Trim() ?? "unknown";
        var posInfo = lastAr != null ? $"pos {deepestPos}/{lastAr.Length}" : "no archive";
        ContentError = $"{errToReport.Message} [{posInfo} @ {where}]";

        Log.Warning("Shader map content failed for {Game} ({Asset}): {Error}", Ar.Game, Ar.Name, ContentError);
    }
}
    public class FShaderMapContent
{
    public int[] ShaderHash;
    public FHashedName[] ShaderTypes;
    public int[] ShaderPermutations;
    public FShader[] Shaders;
    public FShaderPipeline[] ShaderPipelines;
    public EShaderPlatform ShaderPlatform;

    public FShaderMapContent()
    {
        ShaderHash = [];
        ShaderTypes = [];
        ShaderPermutations = [];
        Shaders = [];
        ShaderPipelines = [];
        ShaderPlatform = EShaderPlatform.SP_PCD3D_SM5;
    }

    private static int[] ReadHashTableSafe(FMemoryImageArchive Ar)
    {
        var pos = Ar.Position;
        try
        {
            return Ar.ReadHashTable();
        }
        catch (IndexOutOfRangeException)
        {
            // In some UE4.27 / UE5.0 frozen images, an empty THashTable has HashMask != 0 (e.g. 1) with IndexSize == 0,
            // which causes CUE4Parse's built-in ReadHashTable() to index an empty array.
            Ar.Position = pos;
            var hashPtr = new FFrozenMemoryImagePtr(Ar);
            var nextIndexPtr = new FFrozenMemoryImagePtr(Ar);
            var hashMask = Ar.Read<uint>();
            var indexSize = Ar.Read<uint>();

            if (indexSize == 0 && !hashPtr.IsFrozen && !nextIndexPtr.IsFrozen && hashMask <= 0xFFFF)
                return [];

            throw new LayoutMismatchException($"ReadHashTable out of bounds at pos {pos} (mask={hashMask}, indexSize={indexSize})");
        }
    }

    public virtual void Deserialize(FMemoryImageArchive Ar)
    {
        ShaderMapLayout.Gap(Ar, GetType() == typeof(FMeshMaterialShaderMap) ? "MMSM.Start" : "SMC.Start");
        ShaderHash = ReadHashTableSafe(Ar);
        ShaderMapLayout.Gap(Ar, "SMC.AfterHashTable");
        ShaderTypes = Ar.ReadArray(() => new FHashedName(Ar));
        ShaderMapLayout.Gap(Ar, "SMC.AfterTypes");
        ShaderPermutations = Ar.ReadArray<int>();
        ShaderMapLayout.Gap(Ar, "SMC.AfterPermutations");

        if (ShaderTypes.Length != ShaderPermutations.Length || ShaderTypes.Length > 16384)
            throw new LayoutMismatchException($"ShaderTypes ({ShaderTypes.Length}) != ShaderPermutations ({ShaderPermutations.Length})");

        Shaders = Ar.ReadArrayOfPtrs(() => new FShader(Ar));
        ShaderMapLayout.Gap(Ar, "SMC.AfterShaders");
        ShaderPipelines = Ar.ReadArrayOfPtrs(() => new FShaderPipeline(Ar));
        ShaderMapLayout.Gap(Ar, "SMC.AfterPipelines");

        var defaultPlatformFormat = Ar.Game >= GAME_UE5_2 ? 1 : 0;
        var platformFormat = ShaderMapLayout.Branch(Ar, "SMC.PlatformFormat", defaultPlatformFormat, 1 - defaultPlatformFormat);
        if (platformFormat == 1)
        {
            var shaderPlatform = Ar.ReadFName();
            Enum.TryParse("SP_" + shaderPlatform.PlainText, out ShaderPlatform);

            if (Ar.Game is GAME_MarvelRivals or GAME_Valorant or GAME_DeadByDaylight or GAME_Enginefall)
                Ar.Position += 8;
        }
        else
        {
            ShaderPlatform = Ar.Read<EShaderPlatform>();
            Ar.Position = Ar.Position.Align(8);
            if (Ar.Game is GAME_HonorofKingsWorld)
                Ar.Position += 152;
        }

        ShaderMapLayout.Gap(Ar, "SMC.Tail");
    }

    /// <summary>Throws <see cref="LayoutMismatchException"/> when the parsed data cannot be right.</summary>
    public virtual void Validate()
    {
        if (ShaderTypes.Length != ShaderPermutations.Length || ShaderTypes.Length != Shaders.Length)
            throw new LayoutMismatchException($"Shader arrays disagree: {ShaderTypes.Length} types, {ShaderPermutations.Length} permutations, {Shaders.Length} shaders");

        if (Shaders.Length > 16384 || ShaderPipelines.Length > 4096)
            throw new LayoutMismatchException($"Unreasonable shader counts: {Shaders.Length} shaders, {ShaderPipelines.Length} pipelines");

        if ((int) ShaderPlatform > 63)
            throw new LayoutMismatchException($"Unknown shader platform value {(int) ShaderPlatform}");

        foreach (var shader in Shaders)
            shader?.Validate();

        foreach (var pipeline in ShaderPipelines)
        {
            if (pipeline?.Shaders == null)
                continue;
            foreach (var shader in pipeline.Shaders)
                shader?.Validate();
        }
    }
}

public class FShaderPipeline
{
    private const int SF_NumGraphicsFrequencies = 5;
    public enum EFilter
    {
        EAll,			// All pipelines
        EOnlyShared,	// Only pipelines with shared shaders
        EOnlyUnique,	// Only pipelines with unique shaders
    }

    public FHashedName TypeName;
    public FShader[] Shaders;
    public int[] PermutationIds;

    public FShaderPipeline(FMemoryImageArchive Ar)
    {
        TypeName = new FHashedName(Ar);
        Shaders = new FShader[SF_NumGraphicsFrequencies];
        for (int i = 0; i < Shaders.Length; i++)
        {
            var entryPtrPos = Ar.Position;
            var entryPtr = new FFrozenMemoryImagePtr(Ar);
            if (entryPtr.IsFrozen)
            {
                var targetPos = entryPtrPos + entryPtr.OffsetFromThis;
                if (targetPos < 0 || targetPos >= Ar.Length)
                    throw new LayoutMismatchException($"Invalid pipeline shader pointer offset {entryPtr.OffsetFromThis}");
                Ar.Position = targetPos;
                Shaders[i] = new FShader(Ar);
            }
            Ar.Position = (entryPtrPos + 8).Align(8);
        }
        PermutationIds = Ar.ReadArray<int>(SF_NumGraphicsFrequencies);
    }
}

public class FShader
{
    public FShaderParameterBindings Bindings;
    public FShaderParameterMapInfo ParameterMapInfo;
    public FHashedName[] UniformBufferParameterStructs;
    public FShaderUniformBufferParameter[] UniformBufferParameters;
    public FHashedName Type; // TIndexedPtr<FShaderType>
    public FHashedName VFType; // TIndexedPtr<FVertexFactoryType>
    public FShaderTarget Target;
    public int ResourceIndex;
    public uint NumInstructions;
    public uint SortKey;
    /// <summary>True when the shader type index was found in the pointer table (a wrong layout usually breaks this).</summary>
    public bool TypeResolved;

    private static ulong DecodeIndexedPtr(ulong raw, int tableLen)
    {
        var idx = raw >> 1;
        if (tableLen <= 0 || idx < (ulong) tableLen)
            return idx;

        // Hybrid UE 4.26 / 4.27 indexed pointer packing where TypeIndex is in upper 32 bits or lower 31 bits
        var highIdx = (raw >> 32) > 0 ? (raw >> 32) - 1 : ulong.MaxValue;
        if (highIdx < (ulong) tableLen)
            return highIdx;

        var low31 = (ulong) ((uint) raw >> 1);
        if (low31 < (ulong) tableLen)
            return low31;

        var ue5Idx = ((raw & (((1UL << 23) - 1UL) << 1)) >> 1);
        if (ue5Idx > 0 && ue5Idx - 1 < (ulong) tableLen)
            return ue5Idx - 1;

        return idx;
    }

    public FShader(FMemoryImageArchive Ar)
    {
        if (Ar.Game is GAME_DeadIsland2)
        {
            Bindings = new FShaderParameterBindings(Ar);
            ParameterMapInfo = new FShaderParameterMapInfo(Ar);
            UniformBufferParameterStructs = Ar.ReadArrayDI2(() => new FHashedName(Ar), true);
            UniformBufferParameters = Ar.ReadArrayDI2(Ar.Read<FShaderUniformBufferParameter>);

            var type1 = Ar.Read<ulong>() >> 1;
            Type = Ar.PointerTable is FShaderMapPointerTable pointerTable2 && type1 < (ulong) pointerTable2.Types.Length ? pointerTable2.Types[type1] : new(type1);
            var vfType1 = Ar.Read<ulong>() >> 1;
            VFType = Ar.PointerTable is FShaderMapPointerTable pointerTable3 && vfType1 < (ulong) pointerTable3.VFTypes.Length ? pointerTable3.VFTypes[vfType1] : new(vfType1);
            Target = Ar.Read<FShaderTarget>();
            ResourceIndex = Ar.Read<int>();
            NumInstructions = Ar.Read<uint>();
            TypeResolved = true;
            return;
        }

        ShaderMapLayout.Gap(Ar, "Shader.Start");
        Bindings = new FShaderParameterBindings(Ar);
        ShaderMapLayout.Gap(Ar, "Shader.AfterBindings");
        ParameterMapInfo = new FShaderParameterMapInfo(Ar);
        ShaderMapLayout.Gap(Ar, "Shader.AfterParameterMapInfo");
        UniformBufferParameterStructs = Ar.ReadArray(() => new FHashedName(Ar));
        ShaderMapLayout.Gap(Ar, "Shader.AfterUniformBufferStructs");
        UniformBufferParameters = Ar.ReadArray<FShaderUniformBufferParameter>();
        ShaderMapLayout.Gap(Ar, "Shader.AfterUniformBufferParameters");

        var smPtrTable = Ar.PointerTable as FShaderMapPointerTable;
        var rawType = Ar.Read<ulong>();
        var type = DecodeIndexedPtr(rawType, smPtrTable?.Types.Length ?? 0);
        Type = smPtrTable != null && type < (ulong) smPtrTable.Types.Length ? smPtrTable.Types[type] : new(type);
        TypeResolved = smPtrTable == null || smPtrTable.Types.Length == 0 || type < (ulong) smPtrTable.Types.Length;
        ShaderMapLayout.Gap(Ar, "Shader.AfterType");

        var rawVfType = Ar.Read<ulong>();
        var vfType = DecodeIndexedPtr(rawVfType, smPtrTable?.VFTypes.Length ?? 0);
        VFType = smPtrTable != null && vfType < (ulong) smPtrTable.VFTypes.Length ? smPtrTable.VFTypes[vfType] : new(vfType);
        ShaderMapLayout.Gap(Ar, "Shader.AfterVertexFactoryType");

        Target = Ar.Read<FShaderTarget>();
        ShaderMapLayout.Gap(Ar, "Shader.AfterTarget");
        ResourceIndex = Ar.Read<int>();
        NumInstructions = Ar.Game < GAME_UE5_6 ? Ar.Read<uint>() : 0u;
        var defaultHasSortKey = Ar.Game is >= GAME_UE5_0 and < GAME_UE5_9 ? 1 : 0;
        var hasSortKey = ShaderMapLayout.Branch(Ar, "Shader.HasSortKey", defaultHasSortKey, 1 - defaultHasSortKey);
        SortKey = hasSortKey == 1 ? Ar.Read<uint>() : 0;
        ShaderMapLayout.Gap(Ar, "Shader.Tail");
    }

    public void Validate()
    {
        if (!TypeResolved)
            throw new LayoutMismatchException("Shader type index is outside the pointer table");

        if ((int) Target.Frequency > 12)
            throw new LayoutMismatchException($"Invalid shader frequency {(int) Target.Frequency}");

        if (ResourceIndex < -1 || ResourceIndex > 1_000_000)
            throw new LayoutMismatchException($"Invalid shader resource index {ResourceIndex}");

        if (NumInstructions > 10_000_000)
            throw new LayoutMismatchException($"Invalid instruction count {NumInstructions}");

        if (UniformBufferParameters.Length > 256 || UniformBufferParameterStructs.Length > 256)
            throw new LayoutMismatchException("Unreasonable uniform buffer parameter counts");
    }
}

[JsonConverter(typeof(FShaderParameterBindingsJsonConverter))]
public class FShaderParameterBindings
{
    public FParameter[] Parameters;
    public FResourceParameter[]? Textures;
    public FResourceParameter[]? SRVs;
    public FResourceParameter[]? UAVs;
    public FResourceParameter[]? Samplers;
    public FResourceParameter[]? GraphTextures;
    public FResourceParameter[]? GraphSRVs;
    public FResourceParameter[]? GraphUAVs;
    public FResourceParameter[]? ResourceParameters;
    public FBindlessResourceParameter[] BindlessResourceParameters;
    public FParameterStructReference[] GraphUniformBuffers;
    public FParameterStructReference[] ParameterReferences;

    public uint StructureLayoutHash = 0;
    public ushort RootParameterBufferIndex = 0xFFFF;

    public FShaderParameterBindings() { }

    public FShaderParameterBindings(FMemoryImageArchive Ar)
    {
        if (Ar.Game is GAME_DeadIsland2)
        {
            Parameters = Ar.ReadArrayDI2(Ar.Read<FParameter>, true);
            Textures = Ar.ReadArrayDI2(() => new FResourceParameter(Ar));
            SRVs = Ar.ReadArrayDI2(() => new FResourceParameter(Ar));
            UAVs = Ar.ReadArrayDI2(() => new FResourceParameter(Ar));
            Samplers = Ar.ReadArrayDI2(() => new FResourceParameter(Ar));
            GraphTextures = Ar.ReadArrayDI2(() => new FResourceParameter(Ar));
            GraphSRVs = Ar.ReadArrayDI2(() => new FResourceParameter(Ar));
            GraphUAVs = Ar.ReadArrayDI2(() => new FResourceParameter(Ar));
            ParameterReferences = Ar.ReadArrayDI2(Ar.Read<FParameterStructReference>);
            StructureLayoutHash = Ar.Read<uint>();
            RootParameterBufferIndex = Ar.Read<ushort>();
            Ar.Position = Ar.Position.Align(4);
            return;
        }
        Parameters = Ar.ReadArray<FParameter>();
        ShaderMapLayout.Gap(Ar, "Bindings.AfterParameters");
        var defaultMergedRes = Ar.Game >= GAME_UE4_26 ? 1 : 0;
        var mergedRes = ShaderMapLayout.Branch(Ar, "Bindings.MergedResources", defaultMergedRes, 1 - defaultMergedRes);
        if (mergedRes == 1)
        {
            ResourceParameters = Ar.ReadArray(() => new FResourceParameter(Ar));
        }
        else
        {
            Textures = Ar.ReadArray(() => new FResourceParameter(Ar));
            SRVs = Ar.ReadArray(() => new FResourceParameter(Ar));
            UAVs = Ar.ReadArray(() => new FResourceParameter(Ar));
            Samplers = Ar.ReadArray(() => new FResourceParameter(Ar));
            GraphTextures = Ar.ReadArray(() => new FResourceParameter(Ar));
            GraphSRVs = Ar.ReadArray(() => new FResourceParameter(Ar));
            GraphUAVs = Ar.ReadArray(() => new FResourceParameter(Ar));
        }
        ShaderMapLayout.Gap(Ar, "Bindings.AfterResources");

        BindlessResourceParameters = Ar.Game >= GAME_UE5_1 ? Ar.ReadArray<FBindlessResourceParameter>() : [];
        ShaderMapLayout.Gap(Ar, "Bindings.AfterBindless");
        var defaultHasGraphUbs = Ar.Game >= GAME_UE4_26 ? 1 : 0;
        var hasGraphUbs = ShaderMapLayout.Branch(Ar, "Bindings.HasGraphUBs", defaultHasGraphUbs, 1 - defaultHasGraphUbs);
        GraphUniformBuffers = hasGraphUbs == 1 ? Ar.ReadArray<FParameterStructReference>() : [];
        ShaderMapLayout.Gap(Ar, "Bindings.AfterGraphUniformBuffers");
        ParameterReferences = Ar.ReadArray<FParameterStructReference>();
        if (Ar.Game is GAME_ArenaBreakoutInfinite)
            Ar.Position += 16;
        ShaderMapLayout.Gap(Ar, "Bindings.AfterParameterReferences");

        StructureLayoutHash = Ar.Read<uint>();
        RootParameterBufferIndex = Ar.Read<ushort>();
        Ar.Position = Ar.Position.Align(4);
        ShaderMapLayout.Gap(Ar, "Bindings.Tail");
    }

    public struct FParameter
    {
        public ushort BufferIndex;
        public ushort BaseIndex;
        public ushort ByteOffset;
        public ushort ByteSize;
    }

    public struct FResourceParameter
    {
        public ushort ByteOffset;
        public ushort BaseIndex;
        public EUniformBufferBaseType BaseType = EUniformBufferBaseType.UBMT_INVALID;

        public FResourceParameter(FMemoryImageArchive Ar)
        {
            if (Ar.Game < GAME_UE4_26)
            {
                BaseIndex = Ar.Read<ushort>();
                ByteOffset = Ar.Read<ushort>();
            }
            else
            {
                ByteOffset = Ar.Read<ushort>();
                BaseIndex = Ar.Read<byte>();
                BaseType = Ar.Read<EUniformBufferBaseType>();
            }
        }
    }

    [StructLayout(LayoutKind.Sequential, Size = 6)]
    public struct FBindlessResourceParameter
    {
        public ushort ByteOffset;
        public ushort GlobalConstantOffset;
        public EUniformBufferBaseType BaseType;
    }

    [StructLayout(LayoutKind.Sequential, Size = 4)]
    public struct FParameterStructReference
    {
        public ushort BufferIndex;
        public ushort ByteOffset;
    }
}

public class FShaderParameterBindingsJsonConverter : JsonConverter<FShaderParameterBindings>
{
    public override void WriteJson(JsonWriter writer, FShaderParameterBindings? value, JsonSerializer serializer)
    {
        if (value is null)
        {
            writer.WriteNull();
            return;
        }

        writer.WriteStartObject();
        WriteArray(writer, serializer, nameof(value.Parameters), value.Parameters);
        WriteArray(writer, serializer, nameof(value.Textures), value.Textures);
        WriteArray(writer, serializer, nameof(value.SRVs), value.SRVs);
        WriteArray(writer, serializer, nameof(value.UAVs), value.UAVs);
        WriteArray(writer, serializer, nameof(value.Samplers), value.Samplers);
        WriteArray(writer, serializer, nameof(value.GraphTextures), value.GraphTextures);
        WriteArray(writer, serializer, nameof(value.GraphSRVs), value.GraphSRVs);
        WriteArray(writer, serializer, nameof(value.GraphUAVs), value.GraphUAVs);
        WriteArray(writer, serializer, nameof(value.ResourceParameters), value.ResourceParameters);
        WriteArray(writer, serializer, nameof(value.BindlessResourceParameters), value.BindlessResourceParameters);
        WriteArray(writer, serializer, nameof(value.GraphUniformBuffers), value.GraphUniformBuffers);
        WriteArray(writer, serializer, nameof(value.ParameterReferences), value.ParameterReferences);
        writer.WritePropertyName(nameof(value.StructureLayoutHash));
        writer.WriteValue(value.StructureLayoutHash);
        writer.WritePropertyName(nameof(value.RootParameterBufferIndex));
        writer.WriteValue(value.RootParameterBufferIndex);
        writer.WriteEndObject();
    }

    public override FShaderParameterBindings ReadJson(JsonReader reader, Type objectType, FShaderParameterBindings? existingValue, bool hasExistingValue, JsonSerializer serializer)
    {
        throw new NotImplementedException();
    }

    private static void WriteArray<T>(JsonWriter writer, JsonSerializer serializer, string name, T[]? value)
    {
        if (value is null || value.Length == 0)
            return;

        writer.WritePropertyName(name);
        serializer.Serialize(writer, value);
    }
}

public class FShaderParameterMapInfo
{
    public FShaderParameterInfo[] UniformBuffers;
    public FShaderParameterInfo[] TextureSamplers;
    public FShaderParameterInfo[] SRVs;
    public FShaderLooseParameterBufferInfo[] LooseParameterBuffers;
    public ulong Hash;

    public FShaderParameterMapInfo() { }

    public FShaderParameterMapInfo(FMemoryImageArchive Ar)
    {
        if (Ar.Game is GAME_DeadIsland2)
        {
            UniformBuffers = Ar.ReadArrayDI2(() => new FShaderParameterInfo(Ar), false);
            TextureSamplers = Ar.ReadArrayDI2(() => new FShaderParameterInfo(Ar), false);
            SRVs = Ar.ReadArrayDI2(() => new FShaderParameterInfo(Ar), false);
            LooseParameterBuffers = Ar.ReadArrayDI2(() => new FShaderLooseParameterBufferInfo(Ar), true);
            return;
        }

        var defaultMapVer = Ar.Game >= GAME_UE5_1 ? 1 : 0;
        var mapVer = ShaderMapLayout.Branch(Ar, "MapInfo.Version", defaultMapVer, 1 - defaultMapVer);
        if (mapVer == 1)
        {
            UniformBuffers = Ar.ReadArray(() => new FShaderUniformBufferParameterInfo(Ar), false);
            ShaderMapLayout.Gap(Ar, "MapInfo.AfterUniformBuffers");
            TextureSamplers = Ar.ReadArray(() => new FShaderResourceParameterInfo(Ar), false);
            if (Ar.Game is GAME_DuneAwakening)
                Ar.Position += 16;
            ShaderMapLayout.Gap(Ar, "MapInfo.AfterTextureSamplers");
            SRVs = Ar.ReadArray(() => new FShaderResourceParameterInfo(Ar), false);
        }
        else //4.25-5.0
        {
            UniformBuffers = Ar.ReadArray(() => new FShaderParameterInfo(Ar), false);
            ShaderMapLayout.Gap(Ar, "MapInfo.AfterUniformBuffers");
            TextureSamplers = Ar.ReadArray(() => new FShaderParameterInfo(Ar), false);
            ShaderMapLayout.Gap(Ar, "MapInfo.AfterTextureSamplers");
            SRVs = Ar.ReadArray(() => new FShaderParameterInfo(Ar), false);
        }
        if (Ar.Game is GAME_ArenaBreakoutInfinite or GAME_HonorofKingsWorld)
            Ar.Position += 16;
        ShaderMapLayout.Gap(Ar, "MapInfo.AfterSRVs");
        LooseParameterBuffers = Ar.ReadArray(() => new FShaderLooseParameterBufferInfo(Ar));
        if (Ar.Game is GAME_GearsofWarEDay)
            Ar.Position += 8;
        ShaderMapLayout.Gap(Ar, "MapInfo.AfterLooseParameterBuffers");
        var defaultHasHash = Ar.Game >= GAME_UE4_26 ? 1 : 0;
        var hasHash = ShaderMapLayout.Branch(Ar, "MapInfo.HasHash", defaultHasHash, 1 - defaultHasHash);
        Hash = hasHash == 1 ? Ar.Read<ulong>() : 0;
        if (Ar.Game is GAME_ArenaBreakoutInfinite)
            Ar.Position += 8;
        ShaderMapLayout.Gap(Ar, "MapInfo.Tail");
    }
}

public class FShaderLooseParameterBufferInfo
{
    public ushort BaseIndex, Size;
    public FShaderLooseParameterInfo[] Parameters;

    public FShaderLooseParameterBufferInfo(FMemoryImageArchive Ar)
    {
        BaseIndex = Ar.Read<ushort>();
        Size = Ar.Read<ushort>();
        Ar.Position = Ar.Position.Align(8);
        Parameters = Ar.ReadArray<FShaderLooseParameterInfo>();
    }
}

public class FShaderParameterInfo
{
    public ushort BaseIndex;
    public ushort Size;

    public FShaderParameterInfo(FMemoryImageArchive Ar)
    {
        BaseIndex = Ar.Read<ushort>();
        Size = Ar.Read<ushort>();
    }

    public FShaderParameterInfo() { }
}

public struct FShaderLooseParameterInfo
{
    public ushort BaseIndex, Size;
}

[JsonConverter(typeof(FShaderResourceParameterInfoConverter))]
public class FShaderResourceParameterInfo : FShaderParameterInfo
{
    public byte BufferIndex;
    public EShaderParameterType Type;

    public FShaderResourceParameterInfo(FMemoryImageArchive Ar)
    {
        BaseIndex = Ar.Read<ushort>();
        BufferIndex = Ar.Read<byte>();
        Type = Ar.Read<EShaderParameterType>();
    }
}

public class FShaderResourceParameterInfoConverter : JsonConverter<FShaderResourceParameterInfo>
{
    public override void WriteJson(JsonWriter writer, FShaderResourceParameterInfo? value, JsonSerializer serializer)
    {
        writer.WriteStartObject();
        writer.WritePropertyName(nameof(value.BaseIndex));
        writer.WriteValue(value.BaseIndex);
        writer.WritePropertyName(nameof(value.BufferIndex));
        writer.WriteValue(value.BufferIndex);
        writer.WritePropertyName(nameof(value.Type));
        serializer.Serialize(writer, value.Type);
        writer.WriteEndObject();
    }

    public override FShaderResourceParameterInfo? ReadJson(JsonReader reader, Type objectType, FShaderResourceParameterInfo? existingValue, bool hasExistingValue, JsonSerializer serializer)
    {
        throw new NotImplementedException();
    }
}

[JsonConverter(typeof(StringEnumConverter))]
public enum EShaderParameterType : byte
{
    LooseData,
    UniformBuffer,
    Sampler,
    SRV,
    UAV,

    BindlessSampler,
    BindlessSRV,
    BindlessUAV,

    DescriptorRange,
}

public struct FShaderUniformBufferParameter
{
    public ushort BaseIndex;
}

[JsonConverter(typeof(FShaderUniformBufferParameterInfoConverter))]
public class FShaderUniformBufferParameterInfo : FShaderParameterInfo
{
    public FShaderUniformBufferParameterInfo(FMemoryImageArchive Ar)
    {
        BaseIndex = Ar.Read<ushort>();
    }
}

public class FShaderUniformBufferParameterInfoConverter : JsonConverter<FShaderUniformBufferParameterInfo>
{
    public override void WriteJson(JsonWriter writer, FShaderUniformBufferParameterInfo? value, JsonSerializer serializer)
    {
        writer.WriteStartObject();
        writer.WritePropertyName(nameof(value.BaseIndex));
        writer.WriteValue(value.BaseIndex);
        writer.WriteEndObject();
    }

    public override FShaderUniformBufferParameterInfo? ReadJson(JsonReader reader, Type objectType, FShaderUniformBufferParameterInfo? existingValue, bool hasExistingValue, JsonSerializer serializer)
    {
        throw new NotImplementedException();
    }
}

public struct FShaderTarget
{
    private uint _packed;
    public EShaderFrequency Frequency => (EShaderFrequency) (_packed & 0xF);
    public EShaderPlatform Platform => (EShaderPlatform) ((_packed >> 4) & 0xFFFF); // was 7 bits before 5.0

    public FShaderTarget(uint packed)
    {
        _packed = packed;
    }
}

/** The base type of a value in a shader parameter structure. */
[JsonConverter(typeof(StringEnumConverter))]
public enum EUniformBufferBaseType : byte
{
    UBMT_INVALID,
    UBMT_BOOL,
    UBMT_INT32,
    UBMT_UINT32,
    UBMT_FLOAT32,
    UBMT_TEXTURE,
    UBMT_SRV,
    UBMT_UAV,
    UBMT_SAMPLER,
    UBMT_RDG_TEXTURE,
    UBMT_RDG_TEXTURE_ACCESS,
    UBMT_RDG_TEXTURE_ACCESS_ARRAY,
    UBMT_RDG_TEXTURE_SRV,
    UBMT_RDG_TEXTURE_UAV,
    UBMT_RDG_BUFFER_ACCESS,
    UBMT_RDG_BUFFER_ACCESS_ARRAY,
    UBMT_RDG_BUFFER_SRV,
    UBMT_RDG_BUFFER_UAV,
    UBMT_RDG_UNIFORM_BUFFER,
    UBMT_NESTED_STRUCT,
    UBMT_INCLUDED_STRUCT,
    UBMT_REFERENCED_STRUCT,
    UBMT_RENDER_TARGET_BINDING_SLOTS,

    EUniformBufferBaseType_Num,
    EUniformBufferBaseType_NumBits = 5,
}

public class FGlobalShaderMapContent : FShaderMapContent
{
    public FHashedName HashedSourceFilename;

    public override void Deserialize(FMemoryImageArchive Ar)
    {
        base.Deserialize(Ar);
        ShaderMapLayout.Gap(Ar, "GSMC.AfterBase");
        HashedSourceFilename = new FHashedName(Ar);
    }
}

public class FMaterialShaderMapContent : FShaderMapContent
{
    public FMeshMaterialShaderMap[] OrderedMeshShaderMaps;
    public FMaterialCompilationOutput MaterialCompilationOutput;
    public FSHAHash ShaderContentHash;
    public FName UserSceneTextureOutput;
    public int UserTextureDivisorX = 0;
    public int UserTextureDivisorY = 0;
    public FName ResolutionRelativeToInput;

    public override void Deserialize(FMemoryImageArchive Ar)
    {
        base.Deserialize(Ar);
        ShaderMapLayout.Gap(Ar, "MSMC.AfterBase");

        OrderedMeshShaderMaps = Ar.ReadArrayOfPtrs(() =>
        {
            var meshMaterialShaderMap = new FMeshMaterialShaderMap();
            meshMaterialShaderMap.Deserialize(Ar);

            return meshMaterialShaderMap;
        });
        ShaderMapLayout.Gap(Ar, "MSMC.AfterMeshShaderMaps");

        MaterialCompilationOutput = new FMaterialCompilationOutput(Ar);
        ShaderMapLayout.Gap(Ar, "MSMC.AfterCompilationOutput");
        ShaderContentHash = new FSHAHash(Ar, Ar.Game >= GAME_UE5_8 ? 8 : FSHAHash.SIZE);
        ShaderMapLayout.Gap(Ar, "MSMC.AfterContentHash");

        if (Ar.Game >= GAME_UE5_5)
        {
            UserSceneTextureOutput = Ar.ReadFName();
            UserTextureDivisorX = Ar.Read<int>();
            UserTextureDivisorY = Ar.Read<int>();
            ResolutionRelativeToInput = Ar.ReadFName();
        }
    }

    public override void Validate()
    {
        base.Validate();

        if (OrderedMeshShaderMaps == null || OrderedMeshShaderMaps.Length > 1024)
            throw new LayoutMismatchException($"Unreasonable mesh shader map count {OrderedMeshShaderMaps?.Length}");

        foreach (var meshMap in OrderedMeshShaderMaps)
            meshMap?.Validate();

        MaterialCompilationOutput?.UniformExpressionSet?.Validate();
    }
}

public class FMeshMaterialShaderMap : FShaderMapContent
{
    public FHashedName VertexFactoryTypeName;

    public override void Deserialize(FMemoryImageArchive Ar)
    {
        base.Deserialize(Ar);
        ShaderMapLayout.Gap(Ar, "MMSM.AfterBase");

        VertexFactoryTypeName = new FHashedName(Ar);
    }

    public override void Validate()
    {
        base.Validate();

        if (VertexFactoryTypeName.Hash == 0)
            throw new LayoutMismatchException("Mesh shader map has no vertex factory type");
    }
}

public class FMaterialCompilationOutput
{
    public FUniformExpressionSet UniformExpressionSet;
    public FName[] UserSceneTextureInputs;
    public uint UsedSceneTextures;
    public byte UsedPathTracingBufferTextures;
    public FSubstrateMaterialCompilationOutput? StrataMaterialCompilationOutput;
    public byte UsedDBufferTextures;
    public byte RuntimeVirtualTextureOutputAttributeMask;
    public byte b1;
    public byte b2;
    public byte b3;

    [StructLayout(LayoutKind.Sequential, Size = 4)]
    public struct FSubstrateMaterialCompilationOutput
    {
        public byte SubstrateMaterialType;
        public byte SubstrateClosureCount;
        public byte SubstrateUintPerPixel;
        public byte bUsesComplexSpecialRenderPath;
    }

    public FMaterialCompilationOutput(FMemoryImageArchive Ar)
    {
        UniformExpressionSet = new FUniformExpressionSet(Ar);
        ShaderMapLayout.Gap(Ar, "MCO.AfterUniformExpressionSet");
        UserSceneTextureInputs = Ar.Game >= GAME_UE5_5 ? Ar.ReadArray(Ar.ReadFName) : [];
        UsedSceneTextures = Ar.Read<uint>();
        UsedPathTracingBufferTextures = Ar.Game >= GAME_UE5_3 ? Ar.Read<byte>() : (byte) 0;
        if (Ar.Game >= GAME_UE5_3)
        {
            Ar.Position = Ar.Position.Align(4);
            StrataMaterialCompilationOutput = Ar.Read<FSubstrateMaterialCompilationOutput>();
        }
        ShaderMapLayout.Gap(Ar, "MCO.BeforeFlags");
        UsedDBufferTextures = Ar.Read<byte>();
        RuntimeVirtualTextureOutputAttributeMask = Ar.Read<byte>();
        b1 = Ar.Read<byte>();
        b2 = Ar.Read<byte>();
        b3 = Ar.Game is (>= GAME_UE5_2 and < GAME_UE5_3) or >= GAME_UE5_8 ? Ar.Read<byte>() : (byte) 0;
        Ar.Position = Ar.Position.Align(8);
        ShaderMapLayout.Gap(Ar, "MCO.Tail");
    }
}

public class FUniformExpressionSet
{
    public FMaterialUniformPreshaderHeader[] UniformVectorPreshaders = [];
    public FMaterialUniformPreshaderHeader[] UniformScalarPreshaders = [];
    public FMaterialScalarParameterInfo[] UniformScalarParameters = [];
    public FMaterialVectorParameterInfo[] UniformVectorParameters = [];

    public FMaterialUniformParameterEvaluation[] UniformParameterEvaluations = [];
    public FMaterialUniformPreshaderHeader[] UniformPreshaders = [];
    public FMaterialUniformPreshaderField[]? UniformPreshaderFields;
    public FMaterialNumericParameterInfo[] UniformNumericParameters = [];
    public FMaterialTextureParameterInfo[][] UniformTextureParameters;
    public FMaterialExternalTextureParameterInfo[] UniformExternalTextureParameters;
    public FMaterialTextureCollectionParameterInfo[] UniformTextureCollectionParameters;
    public uint UniformPreshaderBufferSize;
    public FMaterialPreshaderData UniformPreshaderData;
    public byte[]? DefaultValues;
    public FMaterialVirtualTextureStack[] VTStacks;
    public FMaterialCacheTagStack[]? MaterialCacheTagStacks;
    public FGuid[] ParameterCollections;
    public FRHIUniformBufferLayoutInitializer UniformBufferLayoutInitializer;
    public FCompactUniformExpressionSet[]? CompactUniformsVSOptional;

    public FUniformExpressionSet(FMemoryImageArchive Ar)
    {
        var defaultTexCount = Ar.Game switch
        {
            GAME_InfinityNikki => 8,
            >= GAME_UE5_3 => 7,
            >= GAME_UE5_0 => 6,
            GAME_UE4_25 => 6,
            _ => 5,
        };
        var materialTextureParameterTypeCount = ShaderMapLayout.Branch(Ar, "UES.TexParamCount", defaultTexCount, 6, 5, 7);

        UniformTextureParameters = new FMaterialTextureParameterInfo[materialTextureParameterTypeCount][];
        var defaultIsUe5 = Ar.Game >= GAME_UE5_0 ? 1 : 0;
        var isUe5Layout = Ar.Game >= GAME_UE5_0 ? 1 : ShaderMapLayout.Branch(Ar, "UES.IsUE5", defaultIsUe5, 1 - defaultIsUe5);

        if (isUe5Layout == 1)
        {
            if (Ar.Game >= GAME_UE5_6 && Ar.Game != GAME_GearsofWarEDay)
                UniformParameterEvaluations = Ar.ReadArray<FMaterialUniformParameterEvaluation>();
            ShaderMapLayout.Gap(Ar, "UES.AfterParameterEvaluations");

            if (Ar.Game is GAME_Aion2)
                _ = Ar.ReadArray(() => new FMaterialNumericParameterInfo(Ar));
            UniformPreshaders = Ar.ReadArray(Ar.ReadMaterialUniformPreshaderHeader);
            ShaderMapLayout.Gap(Ar, "UES.AfterPreshaders");
            var defaultHasFields = Ar.Game is >= GAME_UE5_1 and < GAME_UE5_8 ? 1 : 0;
            var hasFields = ShaderMapLayout.Branch(Ar, "UES.HasPreshaderFields", defaultHasFields, 1 - defaultHasFields);
            UniformPreshaderFields = hasFields == 1 ? Ar.ReadArray<FMaterialUniformPreshaderField>() : [];
            ShaderMapLayout.Gap(Ar, "UES.AfterPreshaderFields");
            UniformNumericParameters = Ar.ReadArray(() => new FMaterialNumericParameterInfo(Ar));
            ShaderMapLayout.Gap(Ar, "UES.AfterNumericParameters");
            if (Ar.Game is GAME_FateTrigger)
                Ar.Position += 16;
            Ar.ReadArray(UniformTextureParameters, () => Ar.ReadArray(() => new FMaterialTextureParameterInfo(Ar)));
            ShaderMapLayout.Gap(Ar, "UES.AfterTextureParameters");
            UniformExternalTextureParameters = Ar.ReadArray(() => new FMaterialExternalTextureParameterInfo(Ar));
            ShaderMapLayout.Gap(Ar, "UES.AfterExternalTextures");
            var defaultHasTexCol = Ar.Game >= GAME_UE5_5 && Ar.Game is not GAME_FateTrigger ? 1 : 0;
            if (ShaderMapLayout.Branch(Ar, "UES.HasTexCollections", defaultHasTexCol, 1 - defaultHasTexCol) == 1)
                UniformTextureCollectionParameters = Ar.ReadArray(() => new FMaterialTextureCollectionParameterInfo(Ar));
            if (Ar.Game is GAME_LordOfMysteries)
                Ar.Position += 120;
            UniformPreshaderBufferSize = Ar.Read<uint>();
            Ar.Position = Ar.Position.Align(8);
            ShaderMapLayout.Gap(Ar, "UES.BeforePreshaderData");
            UniformPreshaderData = new FMaterialPreshaderData(Ar);
            ShaderMapLayout.Gap(Ar, "UES.AfterPreshaderData");
            DefaultValues = Ar.ReadArray<byte>();
            using var dv = new FByteArchive("DefaultValues", DefaultValues, Ar.Versions);
            foreach (var parameter in UniformNumericParameters)
            {
                if (parameter.DefaultValueOffset > DefaultValues.Length)
                    throw new LayoutMismatchException($"Parameter DefaultValueOffset {parameter.DefaultValueOffset} exceeds DefaultValues length {DefaultValues.Length}");

                dv.Seek(parameter.DefaultValueOffset, SeekOrigin.Begin);
                parameter.Value = parameter.ParameterType switch
                {
                    EMaterialParameterType.Scalar when dv.Position + 4 <= dv.Length => dv.Read<float>(),
                    EMaterialParameterType.Vector when dv.Position + 16 <= dv.Length => dv.Read<FLinearColor>(),
                    EMaterialParameterType.DoubleVector when dv.Position + 16 <= dv.Length => new FVector4(dv),
                    EMaterialParameterType.StaticSwitch when dv.Position + 4 <= dv.Length => dv.ReadFlag(),
                    _ => throw new LayoutMismatchException($"Invalid or out-of-bounds EMaterialParameterType: {parameter.ParameterType} at {dv.Position}/{dv.Length}"),
                };
            }
        }
        else
        {
            UniformVectorPreshaders = Ar.ReadArray(Ar.ReadMaterialUniformPreshaderHeader);
            ShaderMapLayout.Gap(Ar, "UES.AfterVectorPreshaders");
            UniformScalarPreshaders = Ar.ReadArray(Ar.ReadMaterialUniformPreshaderHeader);
            ShaderMapLayout.Gap(Ar, "UES.AfterScalarPreshaders");
            if (Ar.Game is GAME_TheDivisionResurgence)
                Ar.Position += 32;
            UniformScalarParameters = Ar.ReadArray(() => new FMaterialScalarParameterInfo(Ar));
            ShaderMapLayout.Gap(Ar, "UES.AfterScalarParameters");
            UniformVectorParameters = Ar.ReadArray(() => new FMaterialVectorParameterInfo(Ar));
            ShaderMapLayout.Gap(Ar, "UES.AfterVectorParameters");
            Ar.ReadArray(UniformTextureParameters, () => Ar.ReadArray(() => new FMaterialTextureParameterInfo(Ar)));
            ShaderMapLayout.Gap(Ar, "UES.AfterTextureParameters");
            if (Ar.Game is GAME_WutheringWaves)
                Ar.Position += 16;
            UniformExternalTextureParameters = Ar.ReadArray(() => new FMaterialExternalTextureParameterInfo(Ar));
            ShaderMapLayout.Gap(Ar, "UES.AfterExternalTextures");
            UniformPreshaderData = new FMaterialPreshaderData(Ar);
            ShaderMapLayout.Gap(Ar, "UES.AfterPreshaderData");
        }

        if (Ar.Game is GAME_LordOfMysteries)
            Ar.Position += 16;
        ShaderMapLayout.Gap(Ar, "UES.BeforeVTStacks");
        VTStacks = Ar.ReadArray(() => new FMaterialVirtualTextureStack(Ar));
        ShaderMapLayout.Gap(Ar, "UES.AfterVTStacks");
        if (Ar.Game >= GAME_UE5_7 || Ar.Game is GAME_FateTrigger)
            MaterialCacheTagStacks = Ar.ReadArray<FMaterialCacheTagStack>();
        ParameterCollections = Ar.ReadArray<FGuid>();
        ShaderMapLayout.Gap(Ar, "UES.AfterParameterCollections");
        if (Ar.Game is GAME_HogwartsLegacy)
            Ar.Position += 168;
        UniformBufferLayoutInitializer = new FRHIUniformBufferLayoutInitializer(Ar);
        ShaderMapLayout.Gap(Ar, "UES.AfterLayout");
        var defaultHasCompactVS = Ar.Game >= GAME_UE5_8 ? 1 : 0;
        if (ShaderMapLayout.Branch(Ar, "UES.HasCompactVS", defaultHasCompactVS, 1 - defaultHasCompactVS) == 1)
            CompactUniformsVSOptional = Ar.ReadArray(() => new FCompactUniformExpressionSet(Ar));
    }

    public void Validate()
    {
        static void Limit(string what, int count, int max)
        {
            if (count > max)
                throw new LayoutMismatchException($"{what} has {count} entries");
        }

        Limit(nameof(UniformVectorPreshaders), UniformVectorPreshaders.Length, 65536);
        Limit(nameof(UniformScalarPreshaders), UniformScalarPreshaders.Length, 65536);
        Limit(nameof(UniformScalarParameters), UniformScalarParameters.Length, 65536);
        Limit(nameof(UniformVectorParameters), UniformVectorParameters.Length, 65536);
        Limit(nameof(UniformPreshaders), UniformPreshaders.Length, 65536);
        Limit(nameof(UniformNumericParameters), UniformNumericParameters.Length, 65536);
        foreach (var textures in UniformTextureParameters)
        {
            if (textures != null)
                Limit(nameof(UniformTextureParameters), textures.Length, 65536);
        }

        Limit(nameof(VTStacks), VTStacks.Length, 4096);
        Limit(nameof(ParameterCollections), ParameterCollections.Length, 4096);

        var layout = UniformBufferLayoutInitializer;
        if (layout == null)
            throw new LayoutMismatchException("Missing uniform buffer layout");

        if (layout.Name == null || layout.Name.Length > 256 || layout.Name.Any(c => c < 32 || c > 126))
            throw new LayoutMismatchException("Uniform buffer layout name is not readable text");

        if (layout.ConstantBufferSize > (1 << 20) || layout.ConstantBufferSize % 16 != 0)
            throw new LayoutMismatchException($"Invalid constant buffer size {layout.ConstantBufferSize}");

        if (UniformPreshaderData?.Data != null && UniformPreshaderData.Data.Length > (1 << 24))
            throw new LayoutMismatchException("Unreasonable preshader data size");

        var pdataLen = (ulong) (UniformPreshaderData?.Data?.Length ?? 0);
        foreach (var h in UniformVectorPreshaders)
            if (h.OpcodeSize > 0 && (ulong) h.OpcodeOffset + h.OpcodeSize > pdataLen)
                throw new LayoutMismatchException($"Vector preshader [{h.OpcodeOffset}+{h.OpcodeSize}] exceeds preshader data length {pdataLen}");
        foreach (var h in UniformScalarPreshaders)
            if (h.OpcodeSize > 0 && (ulong) h.OpcodeOffset + h.OpcodeSize > pdataLen)
                throw new LayoutMismatchException($"Scalar preshader [{h.OpcodeOffset}+{h.OpcodeSize}] exceeds preshader data length {pdataLen}");
        foreach (var h in UniformPreshaders)
            if (h.OpcodeSize > 0 && (ulong) h.OpcodeOffset + h.OpcodeSize > pdataLen)
                throw new LayoutMismatchException($"Preshader [{h.OpcodeOffset}+{h.OpcodeSize}] exceeds preshader data length {pdataLen}");
    }
}

[StructLayout(LayoutKind.Sequential, Size = 6, Pack = 2)]
public struct FCompactionMetaDataSegment
{
    public ushort SrcOffset;
    public ushort DestOffset;
    public ushort SizeToCopy;
}

public class FCompactUniformExpressionSet
{
    public FRHIUniformBufferLayoutInitializer UniformBufferLayoutInitializer;
    public FCompactionMetaDataSegment[] CompactionSegments;
    public uint UniformPreshaderBufferSize;

    public FCompactUniformExpressionSet(FMemoryImageArchive Ar)
    {
        UniformBufferLayoutInitializer = new FRHIUniformBufferLayoutInitializer(Ar);
        CompactionSegments = Ar.ReadArray<FCompactionMetaDataSegment>();
        UniformPreshaderBufferSize = Ar.Read<uint>();
    }
}

[StructLayout(LayoutKind.Sequential)]
public struct FMaterialCacheTagStack
{
    public FGuid TagGuid;
}

[StructLayout(LayoutKind.Sequential, Size = 4)]
public struct FMaterialUniformParameterEvaluation
{
    public ushort ParameterIndex;
    public ushort BufferOffset;
}

public class FHashedMaterialParameterInfo
{
    public FHashedName Name;
    public int Index;
    [JsonConverter(typeof(StringEnumConverter))]
    public EMaterialParameterAssociation Association;

    public FHashedMaterialParameterInfo(FMemoryImageArchive Ar)
    {
        Name = new FHashedName(Ar);
        Index = Ar.Read<int>();
        Association = Ar.Read<EMaterialParameterAssociation>();
        Ar.Position = Ar.Position.Align(4);
    }
}

public class FMaterialTextureCollectionParameterInfo
{
    public FHashedMaterialParameterInfo ParameterInfo;
    public int TextureCollectionIndex;
    public bool bisVirtualCollection;

    public FMaterialTextureCollectionParameterInfo(FMemoryImageArchive Ar)
    {
        ParameterInfo = new FHashedMaterialParameterInfo(Ar);
        TextureCollectionIndex = Ar.Read<int>();

        if (Ar.Game >= GAME_UE5_7)
        {
            bisVirtualCollection = Ar.ReadBoolean();
        }
    }
}

public class FMemoryImageMaterialParameterInfo
{
    public FName Name;
    public int Index;
    [JsonConverter(typeof(StringEnumConverter))]
    public EMaterialParameterAssociation Association;

    public FMemoryImageMaterialParameterInfo(FMemoryImageArchive Ar)
    {
        Name = Ar.ReadFName();
        Index = Ar.Read<int>();
        Association = Ar.Read<EMaterialParameterAssociation>();
        Ar.Position = Ar.Position.Align(4);
    }
}

public class FMaterialBaseParameterInfo
{
    public readonly FMemoryImageMaterialParameterInfo? ParameterInfo;
    public readonly FHashedMaterialParameterInfo? ParameterInfoOld;
    public readonly string? ParameterName;

    public FMaterialBaseParameterInfo(FMemoryImageArchive Ar)
    {
        if (Ar.Game >= GAME_UE4_26)
        {
            ParameterInfo = new FMemoryImageMaterialParameterInfo(Ar);
        }
        else
        {
            ParameterInfoOld = new FHashedMaterialParameterInfo(Ar);
            ParameterName = Ar.ReadFString();
        }
    }
}

public class FMaterialScalarParameterInfo : FMaterialBaseParameterInfo
{
    public readonly float DefaultValue;

    public FMaterialScalarParameterInfo(FMemoryImageArchive Ar) : base(Ar)
    {
        DefaultValue = Ar.Read<float>();
        Ar.Position = Ar.Position.Align(8);
    }
}

public class FMaterialVectorParameterInfo : FMaterialBaseParameterInfo
{
    public readonly FLinearColor DefaultValue;

    public FMaterialVectorParameterInfo(FMemoryImageArchive Ar) : base(Ar)
    {
        DefaultValue = Ar.Read<FLinearColor>();
    }
}

public class FMaterialTextureParameterInfo : FMaterialBaseParameterInfo
{
    public int TextureIndex = -1;
    [JsonConverter(typeof(StringEnumConverter))]
    public ESamplerSourceMode SamplerSource;
    public byte VirtualTextureLayerIndex = 0;

    public FMaterialTextureParameterInfo(FMemoryImageArchive Ar) : base(Ar)
    {
        TextureIndex = Ar.Read<int>();
        SamplerSource = Ar.Read<ESamplerSourceMode>();
        VirtualTextureLayerIndex = Ar.Read<byte>();
        Ar.Position = Ar.Position.Align(4);
    }
}

public class FMaterialUniformPreshaderHeader
{
    public uint OpcodeOffset;
    public uint OpcodeSize;
    public FMaterialUniformPreshaderHeader() { }

    public FMaterialUniformPreshaderHeader(FMemoryImageArchive Ar)
    {
        OpcodeOffset = Ar.Read<uint>();
        OpcodeSize = Ar.Read<uint>();
    }
}

public class FMaterialUniformPreshaderHeader_5_0 : FMaterialUniformPreshaderHeader
{
    public readonly uint BufferOffset;
    [JsonConverter(typeof(StringEnumConverter))]
    public readonly EValueComponentType ComponentType;
    public readonly byte? NumComponents;

    public FMaterialUniformPreshaderHeader_5_0(FMemoryImageArchive Ar) : base(Ar)
    {
        BufferOffset = Ar.Read<uint>();
        ComponentType = Ar.Read<EValueComponentType>();
        NumComponents = Ar.Read<byte>();
        Ar.Position = Ar.Position.Align(4);
    }
}

public class FMaterialUniformPreshaderHeader_5_1 : FMaterialUniformPreshaderHeader
{
    public readonly uint FieldIndex;
    public readonly uint NumFields;

    public FMaterialUniformPreshaderHeader_5_1(FMemoryImageArchive Ar) : base(Ar)
    {
        FieldIndex = Ar.Read<uint>();
        NumFields = Ar.Read<uint>();
    }
}

public class FMaterialUniformPreshaderHeader_5_8 : FMaterialUniformPreshaderHeader
{
    [JsonConverter(typeof(StringEnumConverter))] public EShaderValueType Type;
    public readonly ushort BufferOffset;

    public FMaterialUniformPreshaderHeader_5_8(FMemoryImageArchive Ar)
    {
        Type = (EShaderValueType) Ar.Read<ushort>();
        BufferOffset = Ar.Read<ushort>();
        OpcodeOffset = Ar.Read<uint>();
        OpcodeSize = Ar.Read<uint>();
    }
}

[StructLayout(LayoutKind.Sequential, Size = 12)]
public struct FMaterialUniformPreshaderField
{
    public uint BufferOffset, ComponentIndex;
    [JsonConverter(typeof(StringEnumConverter))] public EShaderValueType Type;
}

public enum EShaderValueType : byte
{
    Void,
    Float1,
    Float2,
    Float3,
    Float4,
    Double1,
    Double2,
    Double3,
    Double4,
    Int1,
    Int2,
    Int3,
    Int4,
    Bool1,
    Bool2,
    Bool3,
    Bool4,
    Numeric1,
    Numeric2,
    Numeric3,
    Numeric4,
    Float4x4,
    Double4x4,
    DoubleInverse4x4,
    Numeric4x4,
    Struct,
    Object,
    Any,
    Num,
}

public class FMaterialNumericParameterInfo
{
    public FMemoryImageMaterialParameterInfo ParameterInfo;
    [JsonConverter(typeof(StringEnumConverter))] public EMaterialParameterType ParameterType;
    public uint DefaultValueOffset;
    public object? Value;

    public FMaterialNumericParameterInfo(FMemoryImageArchive Ar)
    {
        ParameterInfo = new FMemoryImageMaterialParameterInfo(Ar);
        ParameterType = Ar.ReadMaterialParameterType();
        Ar.Position = Ar.Position.Align(4);
        DefaultValueOffset = Ar.Read<uint>();
    }
}

public enum EMaterialParameterType : byte
{
    Scalar = 0,
    Vector,
    DoubleVector,
    Texture,
    TextureCollection,
    Font,
    RuntimeVirtualTexture,
    SparseVolumeTexture,
    StaticSwitch,
    ParameterCollection,
    NumRuntime,
    StaticComponentMask = NumRuntime,
    Num,
    None = 0xff,
}

public enum ESamplerSourceMode : byte
{
    SSM_FromTextureAsset,
    SSM_Wrap_WorldGroupSettings,
    SSM_Clamp_WorldGroupSettings
}

public class FMaterialExternalTextureParameterInfo(FMemoryImageArchive Ar)
{
    public FName ParameterName = Ar.ReadFName();
    public FGuid ExternalTextureGuid = Ar.Read<FGuid>();
    public int SourceTextureIndex = Ar.Read<int>();
}

public class FMaterialPreshaderData
{
    public FName[]? Names;
    public uint[]? NamesOffset;
    public FPreshaderStructType[]? StructTypes;
    public EValueComponentType[]? StructComponentTypes;
    public byte[] Data;
    public bool bPreshader2;
    public bool bPreFixup;
    public ushort Preshader2TemporarySize;

    public FMaterialPreshaderData(FMemoryImageArchive Ar)
    {
        if (Ar.Game is GAME_DuneAwakening)
            Ar.Position += 56;
        ShaderMapLayout.Gap(Ar, "MPD.Start");

        var defaultHasP2 = Ar.Game >= GAME_UE5_8 ? 1 : 0;
        if (ShaderMapLayout.Branch(Ar, "MPD.HasPreshader2", defaultHasP2, 1 - defaultHasP2) == 1)
        {
            bPreshader2 = Ar.ReadFlag();
            bPreFixup = Ar.ReadFlag();
            Preshader2TemporarySize = Ar.Read<ushort>();
            Ar.Position = Ar.Position.Align(8);
        }

        if (Ar.Game >= GAME_UE4_26)
        {
            Names = Ar.ReadArray(Ar.ReadFName);
        }
        ShaderMapLayout.Gap(Ar, "MPD.AfterNames");

        var defaultMpdVer = Ar.Game >= GAME_UE5_8 || Ar.Game is GAME_GearsofWarEDay ? 3 : Ar.Game >= GAME_UE5_1 ? 2 : Ar.Game >= GAME_UE5_0 ? 1 : 0;
        var mpdVer = defaultMpdVer switch
        {
            3 => ShaderMapLayout.Branch(Ar, "MPD.Version", 3, 2, 1, 0),
            2 => ShaderMapLayout.Branch(Ar, "MPD.Version", 2, 3, 1, 0),
            1 => ShaderMapLayout.Branch(Ar, "MPD.Version", 1, 2, 3, 0),
            _ => ShaderMapLayout.Branch(Ar, "MPD.Version", 0, 1, 2, 3)
        };

        if (mpdVer == 3)
        { }
        else if (mpdVer == 2)
        {
            StructTypes = Ar.ReadArray<FPreshaderStructType>();
            StructComponentTypes = Ar.ReadArray<EValueComponentType>();
        }
        else if (mpdVer == 1)
        {
            NamesOffset = Ar.ReadArray<uint>();
        }
        ShaderMapLayout.Gap(Ar, "MPD.AfterStructInfo");

        if (Ar.Game is GAME_HogwartsLegacy)
            Ar.Position += 96;

        Data = Ar.ReadArray<byte>();
    }
}

public struct FPreshaderStructType
{
    public ulong Hash;
    public int ComponentTypeIndex;
    public int NumComponents;
}

public enum EValueComponentType : byte
{
    Void,
    Float,
    Double,
    Int,
    Bool,
    Numeric,
    Num,
}

public class FMaterialVirtualTextureStack
{
    public uint NumLayers;
    public readonly int[] LayerUniformExpressionIndices = new int[8];
    public int PreallocatedStackTextureIndex;

    public FMaterialVirtualTextureStack(FMemoryImageArchive Ar)
    {
        NumLayers = Ar.Read<uint>();
        Ar.ReadArray(LayerUniformExpressionIndices);
        PreallocatedStackTextureIndex = Ar.Read<int>();
    }
}

public class FRHIUniformBufferLayoutInitializer
{
    public string Name = string.Empty;
    public FRHIUniformBufferResource[] Resources = [];
    public FRHIUniformBufferResource[]? GraphResources;
    public FRHIUniformBufferResource[]? GraphTextures;
    public FRHIUniformBufferResource[]? GraphBuffers;
    public FRHIUniformBufferResource[]? GraphUniformBuffers;
    public FRHIUniformBufferResource[]? UniformBuffers;
    public uint Hash = 0;
    public uint ConstantBufferSize = 0;
    public ushort RenderTargetsOffset = ushort.MaxValue;
    public byte StaticSlot = 255;
    public EUniformBufferBindingFlags BindingFlags = EUniformBufferBindingFlags.Shader;
    public ERHIUniformBufferFlags Flags = ERHIUniformBufferFlags.None;

    private static bool IsValidLayoutCandidate(string? name, uint cbSize) =>
        !string.IsNullOrEmpty(name) &&
        name.Length <= 128 &&
        name.All(c => c >= 32 && c <= 126) &&
        cbSize <= (1u << 20) &&
        cbSize % 16 == 0;

    public FRHIUniformBufferLayoutInitializer(FMemoryImageArchive Ar)
    {
        var startPos = Ar.Position;

        // Try all known UE 4.25 / 4.26.0 (FN 15.50) / 4.26.2 / 4.27 (FN 17.50) / 5.0+ layouts directly at startPos:
        // Mode 0: UE 4.25 / FN 15.50 (8-byte header: ConstantBufferSize + StaticSlot + RenderTargetsOffset, NO bool at +8, 1 Resources array, Name + Hash)
        // Mode 1: UE 4.26.0 / FN 15.50 (8-byte header, NO bool at +8, 6 Resource arrays, NumUsesForDebugging + Name + Hash)
        // Mode 2: UE 4.26.0 / FN 15.50 (8-byte header, NO bool at +8, 6 Resource arrays, Name + Hash without NumUsesForDebugging)
        // Mode 3: UE 4.25 (8-byte header, 1 Resources array, Name + Hash without NumUsesForDebugging)
        // Mode 4: UE 4.26.2 (16-byte header with bHasNonGraphOutputs bool at +8, 6 Resource arrays, NumUsesForDebugging + Name + Hash)
        // Mode 5: UE 4.26.2 (16-byte header with bHasNonGraphOutputs bool at +8, 6 Resource arrays, Name + Hash without NumUsesForDebugging)
        // Mode 6: UE 5.0+ / FN 17.50 (Name first, 6 Resource arrays, Hash + ConstantBufferSize + RenderTargetsOffset + StaticSlot + BindingFlags + Flags)
        int[] candidateOrder = Ar.Game >= GAME_UE5_0
            ? [6, 1, 2, 0, 3, 4, 5]
            : [0, 1, 2, 3, 4, 5, 6];

        Exception? lastErr = null;
        foreach (var mode in candidateOrder)
        {
            try
            {
                Ar.Position = startPos;
                Flags = ERHIUniformBufferFlags.None;
                GraphResources = null;
                GraphTextures = null;
                GraphBuffers = null;
                GraphUniformBuffers = null;
                UniformBuffers = null;

                if (mode == 6)
                {
                    Name = Ar.ReadFString();
                    Resources = Ar.ReadArray<FRHIUniformBufferResource>();
                    GraphResources = Ar.ReadArray<FRHIUniformBufferResource>();
                    GraphTextures = Ar.ReadArray<FRHIUniformBufferResource>();
                    GraphBuffers = Ar.ReadArray<FRHIUniformBufferResource>();
                    GraphUniformBuffers = Ar.ReadArray<FRHIUniformBufferResource>();
                    UniformBuffers = Ar.ReadArray<FRHIUniformBufferResource>();
                    Hash = Ar.Read<uint>();
                    ConstantBufferSize = Ar.Read<uint>();
                    if (Ar.Game is GAME_FateTrigger)
                        Ar.Position += 4;
                    RenderTargetsOffset = Ar.Read<ushort>();
                    StaticSlot = Ar.Read<byte>();
                    BindingFlags = Ar.Read<EUniformBufferBindingFlags>();
                    if (Ar.Game >= GAME_UE5_5)
                    {
                        Flags = Ar.Read<ERHIUniformBufferFlags>();
                    }
                    else
                    {
                        if (Ar.ReadFlag())
                            Flags |= ERHIUniformBufferFlags.HasNonGraphOutputs;
                        if (Ar.ReadFlag())
                            Flags |= ERHIUniformBufferFlags.NoEmulatedUniformBuffer;
                        if (Ar.Game >= GAME_UE5_4 && Ar.ReadFlag())
                            Flags |= ERHIUniformBufferFlags.UniformView;
                    }
                    Ar.Position = Ar.Position.Align(4);
                }
                else
                {
                    ConstantBufferSize = Ar.Read<uint>();
                    StaticSlot = Ar.Read<byte>();
                    Ar.Position += 1;
                    RenderTargetsOffset = Ar.Read<ushort>();

                    // Modes 4 & 5 have the 4-byte bool bHasNonGraphOutputs at +8 (padded to +16);
                    // Modes 0, 1, 2, 3 (FN 15.50 / UE 4.25 / early 4.26) start Resources immediately at +8 (Pos 344)!
                    if (mode is 4 or 5)
                    {
                        if (Ar.ReadFlag())
                            Flags |= ERHIUniformBufferFlags.HasNonGraphOutputs;
                        Ar.Position = Ar.Position.Align(8);
                    }

                    Resources = Ar.ReadArray<FRHIUniformBufferResource>();
                    if (mode is 1 or 2 or 4 or 5)
                    {
                        GraphResources = Ar.ReadArray<FRHIUniformBufferResource>();
                        GraphTextures = Ar.ReadArray<FRHIUniformBufferResource>();
                        GraphBuffers = Ar.ReadArray<FRHIUniformBufferResource>();
                        GraphUniformBuffers = Ar.ReadArray<FRHIUniformBufferResource>();
                        UniformBuffers = Ar.ReadArray<FRHIUniformBufferResource>();
                    }

                    if (mode is 0 or 1 or 4)
                    {
                        _ = Ar.Read<uint>(); // NumUsesForDebugging
                        Ar.Position = Ar.Position.Align(8);
                    }

                    Name = Ar.ReadFString();
                    Hash = Ar.Read<uint>();
                    Ar.Position = Ar.Position.Align(8);
                }

                if (IsValidLayoutCandidate(Name, ConstantBufferSize))
                {
                    ShaderMapLayout.Gap(Ar, "RHIUB.Tail");
                    if (Flags is not ERHIUniformBufferFlags.None)
                        Flags &= ~ERHIUniformBufferFlags.None;
                    return;
                }
            }
            catch (Exception ex)
            {
                lastErr ??= ex;
            }
        }

        throw lastErr ?? new LayoutMismatchException($"Failed to match FRHIUniformBufferLayoutInitializer at pos {startPos}");
    }
}

[Flags]
[JsonConverter(typeof(StringEnumConverter))]
public enum ERHIUniformBufferFlags : byte
{
    None = 0,
    NoEmulatedUniformBuffer = 1 << 0,
    NeedsReflectedMembers = 1 << 1,
    HasNonGraphOutputs = 1 << 2,
    UniformView = 1 << 3,
};

[StructLayout(LayoutKind.Sequential, Size = 4)]
public struct FRHIUniformBufferResource
{
    public ushort MemberOffset;
    [JsonConverter(typeof(StringEnumConverter))]
    public EUniformBufferBaseType MemberType;
}

public class FShaderMapResourceCode(FArchive Ar)
{
    public FSHAHash ResourceHash = new FSHAHash(Ar, Ar.Game >= GAME_UE5_8 ? 8 : FSHAHash.SIZE);
    public FSHAHash[] ShaderHashes = Ar.Game >= GAME_UE5_8 ? Ar.ReadArray(() => new FSHAHash(Ar, 8)) : Ar.ReadArray(() => new FSHAHash(Ar));
    public FShaderEntry[] ShaderEntries = Ar.Game < GAME_UE5_5 ? Ar.ReadArray(() => new FShaderEntry(Ar)) : [];
    public FShaderCodeResource[] ShaderCodeResources = Ar.Game >= GAME_UE5_5 ? Ar.ReadArray(() => new FShaderCodeResource(Ar)) : [];
}

public class FShaderEntry(FArchive Ar)
{
    public byte[] Code = Ar.ReadArray<byte>();
    public int UncompressedSize = Ar.Read<int>();
    public EShaderFrequency Frequency = Ar.Read<EShaderFrequency>();
}

public class FShaderCodeResource
{
    public struct FHeader
    {
        public int UncompressedSize = 0;
        public int ShaderCodeSize = 0;
        public EShaderFrequency Frequency = EShaderFrequency.SF_NumFrequencies;
        byte _Pad0 = 0;
        ushort _Pad1 = 0;

        public FHeader() { }
    };

    public FHeader Header;
    public FSharedBuffer Code;
    public FCompressedBuffer? Symbols;

    public FShaderCodeResource(FArchive Ar)
    {
        var headerBuffer = new FSharedBuffer(Ar);
        using var headerAr = new FByteArchive("FShaderCodeResource::Header", headerBuffer.Data, Ar.Versions);
        Header = headerAr.Read<FHeader>();
        Code = new FSharedBuffer(Ar);
        if (Ar.Game >= GAME_UE5_6)
            Symbols = new FCompressedBuffer(Ar);
    }
}

public class FSharedBuffer
{
    public long Len;
    [JsonIgnore] public byte[] Data;

    public FSharedBuffer(FArchive Ar)
    {
        Len = Ar.Read<long>();
        Data = Ar.ReadArray<byte>((int) Len);
    }
}

public class FMemoryImageResult
{
    public FPlatformTypeLayoutParameters LayoutParameters = new FPlatformTypeLayoutParameters();
    [JsonIgnore] public byte[] FrozenObject = [];
    public FMemoryImageVTable[] VTables = [];
    public FMemoryImageName[] ScriptNames = [];
    public FMemoryImageName[] MinimalNames = [];

    public void LoadFromArchive(FMaterialResourceProxyReader Ar, FPointerTableBase pointerTable)
        => LoadFromArchive(Ar, pointerTable, Ar.bUseNewFormat, Ar.bUseNewFormat, Ar.bUseNewFormat);

    internal void LoadFromArchive(FMaterialResourceProxyReader Ar, FPointerTableBase pointerTable, bool pointerTableFirst, bool typeDepsFirst, bool hasLayoutParams)
    {
        LayoutParameters = hasLayoutParams ? new FPlatformTypeLayoutParameters(Ar) : new();

        var frozenSize = Ar.Read<uint>();
        if (frozenSize < 32 || frozenSize > Ar.Length - Ar.Position)
            throw new LayoutMismatchException($"Invalid frozenSize {frozenSize} at pos {Ar.Position} (length {Ar.Length})");

        FrozenObject = Ar.ReadBytes((int) frozenSize);

        if (pointerTableFirst)
        {
            pointerTable.LoadFromArchive(Ar, typeDepsFirst);
        }

        var numVTables = Ar.Read<int>();
        var numScriptNames = Ar.Read<int>();
        var numMinimalNames = Ar.Game >= GAME_UE4_26 ? Ar.Read<int>() : 0;

        if (numVTables < 0 || numVTables > 16384 || numScriptNames < 0 || numScriptNames > 16384 || numMinimalNames < 0 || numMinimalNames > 16384)
            throw new LayoutMismatchException($"Invalid table counts: VTables={numVTables}, ScriptNames={numScriptNames}, MinimalNames={numMinimalNames}");

        VTables = Ar.ReadArray(numVTables, () => new FMemoryImageVTable(Ar));
        ScriptNames = Ar.ReadArray(numScriptNames, () => new FMemoryImageName(Ar));
        MinimalNames = Ar.ReadArray(numMinimalNames, () => new FMemoryImageName(Ar));

        if (!pointerTableFirst)
        {
            pointerTable.LoadFromArchive(Ar, typeDepsFirst);
        }
    }

    internal Dictionary<int, (FName, bool)> GetNames(int maxOffset = int.MaxValue)
    {
        var names = new Dictionary<int, (FName, bool)>();

        foreach (var name in ScriptNames)
        {
            foreach (var patch in name.Patches)
            {
                if (patch.Offset >= 0 && patch.Offset <= maxOffset - 8)
                    names[patch.Offset] = (name.Name, true);
            }
        }
        foreach (var name in MinimalNames)
        {
            foreach (var patch in name.Patches)
            {
                if (patch.Offset >= 0 && patch.Offset <= maxOffset - 8)
                    names[patch.Offset] = (name.Name, false);
            }
        }

        return names;
    }

    public struct FMemoryImageVTablePatch
    {
        public int VTableOffset;
        public int Offset;
    }

    public class FMemoryImageVTable(FArchive Ar)
    {
        public ulong TypeNameHash = Ar.Read<ulong>();
        public FMemoryImageVTablePatch[] Patches = Ar.ReadArray<FMemoryImageVTablePatch>();
    }
}

public struct FMemoryImageNamePatch
{
    public int Offset;
}

public class FMemoryImageName
{
    public FName Name;
    public FMemoryImageNamePatch[] Patches;

    public FMemoryImageName(FArchive Ar)
    {
        Name = Ar.ReadFString();
        Patches = Ar.ReadArray<FMemoryImageNamePatch>();
    }

    public override string ToString() => $"{Name}: x{Patches.Length} Patches";
}

public class FShaderMapPointerTable : FPointerTableBase
{
    public FHashedName[] Types = [];
    public FHashedName[] VFTypes = [];

    public override void LoadFromArchive(FMaterialResourceProxyReader Ar)
        => LoadFromArchive(Ar, Ar.bUseNewFormat);

    public override void LoadFromArchive(FMaterialResourceProxyReader Ar, bool typeDepsFirst)
    {
        if (typeDepsFirst)
            base.LoadFromArchive(Ar, true);
        var NumTypes = Ar.Read<int>();
        var NumVFTypes = Ar.Read<int>();
        if (NumTypes < 0 || NumTypes > 16384 || NumVFTypes < 0 || NumVFTypes > 16384)
            throw new LayoutMismatchException($"Invalid pointer table counts: Types={NumTypes}, VFTypes={NumVFTypes}");

        Types = Ar.ReadArray(NumTypes, () => new FHashedName(Ar));
        VFTypes = Ar.ReadArray(NumVFTypes, () => new FHashedName(Ar));
        if (!typeDepsFirst && this is not FNiagaraShaderMapPointerTable)
            base.LoadFromArchive(Ar, false);
    }
}

[JsonConverter(typeof(FHashedNameJsonConverter))]
public struct FHashedName
{
    public ulong Hash;

    public FHashedName(ulong value)
    {
        Hash = value;
    }

    public FHashedName(FArchive Ar)
    {
        Hash = Ar.Read<ulong>();
    }

    public override string ToString()
    {
        return Hash.ToString("X16");
    }
}

public class FHashedNameJsonConverter : JsonConverter<FHashedName>
{
    public override void WriteJson(JsonWriter writer, FHashedName value, JsonSerializer serializer)
    {
        if (HashedNamesProvider.TryGetEntry(value.Hash, out var name))
        {
            writer.WriteValue(name);
            return;
        }

        writer.WriteValue(value.Hash);
    }

    public override FHashedName ReadJson(JsonReader reader, Type objectType, FHashedName existingValue, bool hasExistingValue, JsonSerializer serializer)
    {
        throw new NotImplementedException();
    }
}

public class FPointerTableBase
{
    public FTypeLayoutDesc[] TypeDependencies = [];

    public virtual void LoadFromArchive(FMaterialResourceProxyReader Ar)
        => LoadFromArchive(Ar, Ar.bUseNewFormat);

    public virtual void LoadFromArchive(FMaterialResourceProxyReader Ar, bool useNewFormat)
    {
        var count = Ar.Read<int>();
        if (count < 0 || count > 16384)
            throw new LayoutMismatchException($"Invalid TypeDependencies count {count}");
        TypeDependencies = Ar.ReadArray(count, () => new FTypeLayoutDesc(Ar, useNewFormat));
    }

    protected void BaseLoadFromArchive(FMaterialResourceProxyReader Ar)
    {
        LoadFromArchive(Ar, Ar.bUseNewFormat);
    }
}

public class FTypeLayoutDesc
{
    public readonly object Name;
    public readonly uint SavedLayoutSize;
    public readonly FSHAHash SavedLayoutHash;

    public FTypeLayoutDesc(FMaterialResourceProxyReader Ar) : this(Ar, Ar.bUseNewFormat) { }

    public FTypeLayoutDesc(FMaterialResourceProxyReader Ar, bool useNewFormat)
    {
        var startPos = Ar.Position;
        var readAsString = false;

        if (useNewFormat && startPos + 8 <= Ar.Length)
        {
            var strLen = Ar.Read<int>();
            if (strLen > 0 && strLen < 256 && startPos + 4 + strLen <= Ar.Length)
            {
                var firstByte = Ar.Read<byte>();
                // Valid UE type names start with ASCII identifier characters ('F', 'T', 'U', 'A', etc.)
                if (firstByte is (>= (byte) 'A' and <= (byte) 'Z') or (>= (byte) 'a' and <= (byte) 'z') or (byte) '_')
                    readAsString = true;
            }
            Ar.Position = startPos;
        }

        if (readAsString)
        {
            var str = Ar.ReadFString();
            Name = str;
            HashedNamesProvider.TryAdd(str);
        }
        else
        {
            Name = new FHashedName(Ar);
        }

        SavedLayoutSize = Ar.Read<uint>();
        if (SavedLayoutSize == 0 || SavedLayoutSize > 1024 * 1024)
            throw new LayoutMismatchException($"Invalid FTypeLayoutDesc SavedLayoutSize {SavedLayoutSize}");

        SavedLayoutHash = new FSHAHash(Ar);
    }
}

public class FMaterialShaderMap : TShaderMap<FMaterialShaderMapContent, FShaderMapPointerTable>
{
    public FMaterialShaderMapId ShaderMapId;

    /// <summary>Set for a shader map from before memory images, which has no frozen content.</summary>
    [JsonIgnore] public FLegacyMaterialShaderMap? Legacy;

    public FMaterialShaderMap()
    {
        ShaderMapId = new FMaterialShaderMapId();
    }

    internal void UseLegacy(FLegacyMaterialShaderMap legacy)
    {
        Legacy = legacy;
        ShaderMapId.QualityLevel = legacy.QualityLevel;
        ShaderMapId.FeatureLevel = legacy.FeatureLevel;
        ShaderMapId.CookedShaderMapIdHash = legacy.Id;
        ShaderPlatform = legacy.Platform;
        FrozenArchive = new FMemoryImageResult();
        ContentError = "Shader map from before UE memory images. Read by the material worker.";
    }

    public new void Deserialize(FMaterialResourceProxyReader Ar)
    {
        if (Ar.Game >= GAME_UE6_0)
        {
            base.Deserialize(Ar);
            ShaderMapId = new FMaterialShaderMapId(Ar);
            return;
        }

        ShaderMapId = new FMaterialShaderMapId(Ar);
        var afterIdPos = Ar.Position;

        var d = Ar.bUseNewFormat;
        // Test combinations of (pointerTableFirst, typeDepsFirst, hasLayoutParams, trailingNewFormat) at exact offset 0
        (bool ptrFirst, bool depsFirst, bool hasLayout, bool trailNew)[] modes =
        [
            (d, d, d, d),
            (true, false, d, d),
            (true, true, d, d),
            (false, false, d, d),
            (false, true, d, d),
            (true, false, false, false),
            (true, true, false, false),
            (false, false, true, false),
            (true, true, true, true),
            (false, false, false, false),
        ];

        Exception? firstError = null;
        for (var i = 0; i < modes.Length; i++)
        {
            var (ptrFirst, depsFirst, hasLayout, trailNew) = modes[i];
            if (i > 0 && ptrFirst == d && depsFirst == d && hasLayout == d && trailNew == d)
                continue;

            try
            {
                Ar.Position = afterIdPos;
                var smTable = new FShaderMapPointerTable();
                Content = new FMaterialShaderMapContent();
                PointerTable = smTable;

                FrozenArchive = new FMemoryImageResult();
                FrozenArchive.LoadFromArchive(Ar, PointerTable, ptrFirst, depsFirst, hasLayout);
                ParseContent(Ar);
                DeserializeShaderCode(Ar, trailNew);

                if (i > 0)
                {
                    ShaderMapLayout.Record(
                        $"Auto-matched outer FMaterialShaderMap: ptrFirst={ptrFirst}, depsFirst={depsFirst}, hasLayout={hasLayout}, trailNew={trailNew} (frozenSize={FrozenArchive.FrozenObject.Length}, types={smTable.Types.Length}, deps={smTable.TypeDependencies.Length})");
                }
                return;
            }
            catch (Exception ex)
            {
                firstError ??= ex;
            }
        }

        throw firstError!;
    }
}

public class FGlobalShaderMap : TShaderMap<FGlobalShaderMapContent, FShaderMapPointerTable>;

public class FMaterialShaderMapId
{
    [JsonConverter(typeof(StringEnumConverter))]
    public EMaterialQualityLevel QualityLevel;
    [JsonConverter(typeof(StringEnumConverter))]
    public ERHIFeatureLevel FeatureLevel;
    public FSHAHash? CookedShaderMapIdHash;
    public FPlatformTypeLayoutParameters? LayoutParams;

    public FMaterialShaderMapId() { }

    public FMaterialShaderMapId(FArchive Ar)
    {
        var bIsLegacyPackage = Ar.Ver < EUnrealEngineObjectUE4Version.PURGED_FMATERIAL_COMPILE_OUTPUTS;

        if (Ar.Game == GAME_OnePieceAmbition)
        {
            Ar.Position += 20;
        }

        if (!bIsLegacyPackage)
        {
            QualityLevel = Ar.Game >= GAME_UE5_2 ? (EMaterialQualityLevel) Ar.Read<byte>() : (EMaterialQualityLevel) Ar.Read<int>();
            FeatureLevel = (ERHIFeatureLevel) Ar.Read<int>();
            if (Ar.Game is GAME_ArenaBreakoutInfinite or GAME_ArenaBreakoutMobile)
                Ar.Position += 4;
            if (Ar.Game is GAME_RocoKingdomWorld)
            {
                (QualityLevel, FeatureLevel) = ((EMaterialQualityLevel) FeatureLevel, (ERHIFeatureLevel) QualityLevel);
                Ar.Position += 16;
            }
        }
        else if (Ar.Ver > EUnrealEngineObjectUE4Version.MATERIAL_QUALITY_LEVEL_SWITCH)
        {
            var legacyQualityLevel = (EMaterialQualityLevel) Ar.Read<byte>();
        }
        if (Ar.Game == GAME_TheFirstDescendant)
            Ar.Position += 4;
        CookedShaderMapIdHash = new FSHAHash(Ar, Ar.Game >= GAME_UE5_8 ? 8 : FSHAHash.SIZE);

        if (!bIsLegacyPackage)
        {
            LayoutParams = new FPlatformTypeLayoutParameters(Ar);
        }
    }
}

public class FPlatformTypeLayoutParameters
{
    public uint MaxFieldAlignment;
    [JsonConverter(typeof(StringEnumConverter))]
    public EFlags Flags;

    public FPlatformTypeLayoutParameters()
    {
        MaxFieldAlignment = 0xffffffff;
    }

    public FPlatformTypeLayoutParameters(FArchive Ar)
    {
        MaxFieldAlignment = Ar.Read<uint>();
        Flags = Ar.Read<EFlags>();
    }

    [Flags]
    public enum EFlags
    {
        Flag_Initialized = 1 << 0,
        Flag_Is32Bit = 1 << 1,
        Flag_AlignBases = 1 << 2,
        Flag_WithEditorOnly = 1 << 3,
        Flag_WithRaytracing = 1 << 4,
    }
}

[Flags]
[JsonConverter(typeof(StringEnumConverter))]
public enum EUniformBufferBindingFlags : byte
{
    Shader = 1 << 0,
    Static = 1 << 1,
    StaticAndShader = Static | Shader
}

[JsonConverter(typeof(StringEnumConverter))]
public enum EShaderPlatform : byte
{
    SP_PCD3D_SM5 = 0,
    SP_OPENGL_SM4 = 1,
    SP_PS4 = 2,
    SP_OPENGL_PCES2 = 3,
    SP_XBOXONE_D3D12 = 4,
    SP_PCD3D_SM4 = 5,
    SP_OPENGL_SM5 = 6,
    SP_PCD3D_ES2 = 7,
    SP_OPENGL_ES2_ANDROID = 8,
    SP_OPENGL_ES2_WEBGL = 9,
    SP_OPENGL_ES2_IOS = 10,
    SP_METAL = 11,
    SP_METAL_MRT = 12,
    SP_PCD3D_ES3_1 = 14,
    SP_OPENGL_PCES3_1 = 15,
    SP_METAL_SM5 = 16,
    SP_VULKAN_PCES3_1 = 17,
    SP_METAL_SM5_NOTESS_REMOVED = 18,
    SP_VULKAN_SM5 = 20,
    SP_VULKAN_ES3_1_ANDROID = 21,
    SP_METAL_MACES3_1 = 22,
    SP_OPENGL_ES3_1_ANDROID = 24,
    SP_METAL_MRT_MAC = 27,
    SP_VULKAN_SM5_LUMIN_REMOVED = 28,
    SP_VULKAN_ES3_1_LUMIN_REMOVED = 29,
    SP_METAL_TVOS = 30,
    SP_METAL_MRT_TVOS = 31,
    SP_StaticPlatform_First = 32,
    DDPI_EXTRA_SHADERPLATFORMS,
    SP_StaticPlatform_Last = SP_StaticPlatform_First + 16 - 1,
    SP_VULKAN_SM5_ANDROID = SP_StaticPlatform_Last + 1,
    SP_PCD3D_SM6,
    SP_NumPlatforms,
    SP_NumBits = 7,
}
