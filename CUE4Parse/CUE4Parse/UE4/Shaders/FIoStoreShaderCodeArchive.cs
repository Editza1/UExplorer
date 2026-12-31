using System.Runtime.InteropServices;
using CUE4Parse.Compression;
using CUE4Parse.UE4.IO.Objects;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Readers;
using Newtonsoft.Json;

namespace CUE4Parse.UE4.Shaders;

[JsonConverter(typeof(FIoStoreShaderCodeArchiveConverter))]
public class FIoStoreShaderCodeArchive : FRHIShaderLibrary
{
    /** Hashes of all shadermaps in the library */
    public readonly FSHAHash[] ShaderMapHashes;
    /** Output hashes of all shaders in the library */
    public readonly FSHAHash[] ShaderHashes;
    /** Chunk Ids (essentially hashes) of the shader groups - needed to be serialized as they are used for preloading. */
    public readonly FIoChunkId[] ShaderGroupIoHashes;
    /** An array of a shadermap descriptors. Each shadermap can reference an arbitrary number of shaders */
    public readonly FIoStoreShaderMapEntry[] ShaderMapEntries;
    /** An array of all shaders descriptors, deduplicated */
    public readonly FIoStoreShaderCodeEntry[] ShaderEntries;
    /** An array of shader group descriptors */
    public readonly FIoStoreShaderGroupEntry[] ShaderGroupEntries;
    /** Flat array of shaders referenced by all shadermaps. Each shadermap has a range in this array, beginning of which is
      * stored as ShaderIndicesOffset in the shadermap's descriptor (FIoStoreShaderMapEntry).
      * This is also used by the shader groups. */
    public readonly uint[] ShaderIndices;

    public FIoStoreShaderCodeArchive(FArchive Ar)
    {
        ShaderMapHashes = Ar.Game >= GAME_UE5_8 ? Ar.ReadArray(() => new FSHAHash(Ar, 8)) : Ar.ReadArray(() => new FSHAHash(Ar));
        ShaderHashes = Ar.Game >= GAME_UE5_8 ? Ar.ReadArray(() => new FSHAHash(Ar, 8)) : Ar.ReadArray(() => new FSHAHash(Ar));
        ShaderGroupIoHashes = Ar.ReadArray<FIoChunkId>();
        ShaderMapEntries = Ar.ReadArray<FIoStoreShaderMapEntry>();
        ShaderEntries = Ar.ReadArray<FIoStoreShaderCodeEntry>();
        ShaderGroupEntries = Ar.ReadArray<FIoStoreShaderGroupEntry>();
        ShaderIndices = Ar.ReadArray<uint>();
    }

    public FIoStoreShaderCodeArchive(
        FSHAHash[] shaderMapHashes,
        FSHAHash[] shaderHashes,
        FIoChunkId[] shaderGroupIoHashes,
        FIoStoreShaderMapEntry[] shaderMapEntries,
        FIoStoreShaderCodeEntry[] shaderEntries,
        FIoStoreShaderGroupEntry[] shaderGroupEntries,
        uint[] shaderIndices)
    {
        ShaderMapHashes = shaderMapHashes;
        ShaderHashes = shaderHashes;
        ShaderGroupIoHashes = shaderGroupIoHashes;
        ShaderMapEntries = shaderMapEntries;
        ShaderEntries = shaderEntries;
        ShaderGroupEntries = shaderGroupEntries;
        ShaderIndices = shaderIndices;
    }

    /// <summary>
    /// Resolves only the shader code required by a single shader map. IoStore shader libraries store code in
    /// independently compressed shader-group chunks; this method loads just the groups referenced by the map.
    /// </summary>
    public FResolvedIoStoreShaderMapCode ResolveShaderMapCode(int shaderMapIndex, Func<FIoChunkId, byte[]> readChunk)
    {
        if ((uint) shaderMapIndex >= (uint) ShaderMapEntries.Length)
            throw new ArgumentOutOfRangeException(nameof(shaderMapIndex));

        var mapEntry = ShaderMapEntries[shaderMapIndex];
        var requestedShaderIndices = new uint[checked((int) mapEntry.NumShaders)];
        for (var i = 0; i < requestedShaderIndices.Length; i++)
        {
            var flatIndex = checked((int) mapEntry.ShaderIndicesOffset + i);
            if ((uint) flatIndex >= (uint) ShaderIndices.Length)
                throw new InvalidDataException($"Shader map {shaderMapIndex} references shader-indices entry {flatIndex}, but only {ShaderIndices.Length} entries exist");

            requestedShaderIndices[i] = ShaderIndices[flatIndex];
        }

        var requestedSet = requestedShaderIndices.ToHashSet();
        var requiredGroups = requestedShaderIndices
            .Select(shaderIndex => GetShaderEntry(shaderIndex).ShaderGroupIndex)
            .Distinct()
            .ToArray();

        CompressionMethod? compressionMethod = null;
        var resolved = new Dictionary<uint, byte[]>(requestedShaderIndices.Length);

        foreach (var groupIndex in requiredGroups)
        {
            if (groupIndex >= (uint) ShaderGroupEntries.Length || groupIndex >= (uint) ShaderGroupIoHashes.Length)
                throw new InvalidDataException($"Shader group index {groupIndex} is outside the shader-library header");

            var groupEntry = ShaderGroupEntries[checked((int) groupIndex)];
            var groupData = readChunk(ShaderGroupIoHashes[checked((int) groupIndex)]);
            groupData = DecompressShaderGroup(groupData, groupEntry, ref compressionMethod);

            var groupShaders = GetShadersInGroup(groupIndex, groupEntry);
            for (var i = 0; i < groupShaders.Count; i++)
            {
                var (shaderIndex, startOffset) = groupShaders[i];
                var endOffset = i + 1 < groupShaders.Count
                    ? groupShaders[i + 1].Offset
                    : checked((int) groupEntry.UncompressedSize);

                if (startOffset < 0 || endOffset < startOffset || endOffset > groupData.Length)
                    throw new InvalidDataException(
                        $"Shader {shaderIndex} has invalid group byte range [{startOffset}, {endOffset}) for group {groupIndex} with {groupData.Length} bytes");

                if (requestedSet.Contains(shaderIndex))
                    resolved[shaderIndex] = groupData[startOffset..endOffset];
            }
        }

        var shaders = new FResolvedIoStoreShaderCode[requestedShaderIndices.Length];
        for (var i = 0; i < requestedShaderIndices.Length; i++)
        {
            var shaderIndex = requestedShaderIndices[i];
            if (!resolved.TryGetValue(shaderIndex, out var code))
                throw new InvalidDataException($"Shader {shaderIndex} from shader map {shaderMapIndex} was not resolved from its shader group");

            var entry = GetShaderEntry(shaderIndex);
            if (shaderIndex >= (uint) ShaderHashes.Length)
                throw new InvalidDataException($"Shader index {shaderIndex} has no corresponding shader hash");

            shaders[i] = new FResolvedIoStoreShaderCode(
                shaderIndex,
                ShaderHashes[checked((int) shaderIndex)],
                entry.Frequency,
                entry.ShaderGroupIndex,
                entry.UncompressedOffsetInGroup,
                code);
        }

        return new FResolvedIoStoreShaderMapCode(shaderMapIndex, ShaderMapHashes[shaderMapIndex], compressionMethod, shaders);
    }

    private FIoStoreShaderCodeEntry GetShaderEntry(uint shaderIndex)
    {
        if (shaderIndex >= (uint) ShaderEntries.Length)
            throw new InvalidDataException($"Shader index {shaderIndex} is outside the shader-entry array ({ShaderEntries.Length})");
        return ShaderEntries[checked((int) shaderIndex)];
    }

    private List<(uint ShaderIndex, int Offset)> GetShadersInGroup(uint groupIndex, FIoStoreShaderGroupEntry groupEntry)
    {
        var shaders = new List<(uint ShaderIndex, int Offset)>(checked((int) groupEntry.NumShaders));
        for (var i = 0; i < checked((int) groupEntry.NumShaders); i++)
        {
            var flatIndex = checked((int) groupEntry.ShaderIndicesOffset + (int) i);
            if ((uint) flatIndex >= (uint) ShaderIndices.Length)
                throw new InvalidDataException($"Shader group {groupIndex} references shader-indices entry {flatIndex}, but only {ShaderIndices.Length} entries exist");

            var shaderIndex = ShaderIndices[flatIndex];
            var shaderEntry = GetShaderEntry(shaderIndex);
            if (shaderEntry.ShaderGroupIndex != groupIndex)
                throw new InvalidDataException(
                    $"Shader {shaderIndex} points to group {shaderEntry.ShaderGroupIndex}, but group {groupIndex} claims it");

            shaders.Add((shaderIndex, checked((int) shaderEntry.UncompressedOffsetInGroup)));
        }

        shaders.Sort(static (left, right) => left.Offset.CompareTo(right.Offset));
        return shaders;
    }

    private static byte[] DecompressShaderGroup(byte[] groupData, FIoStoreShaderGroupEntry entry, ref CompressionMethod? compressionMethod)
    {
        if (entry.CompressedSize == entry.UncompressedSize)
        {
            if ((uint) groupData.Length != entry.UncompressedSize)
                throw new InvalidDataException(
                    $"Uncompressed shader group expected {entry.UncompressedSize} bytes but IoStore returned {groupData.Length}");
            return groupData;
        }

        if ((uint) groupData.Length != entry.CompressedSize)
            throw new InvalidDataException(
                $"Compressed shader group expected {entry.CompressedSize} bytes but IoStore returned {groupData.Length}");

        if (compressionMethod is { } knownMethod)
            return CUE4Parse.Compression.Compression.Decompress(groupData, checked((int) entry.UncompressedSize), knownMethod);

        var candidates = GetCompressionCandidates(groupData);
        Exception? lastException = null;
        foreach (var candidate in candidates)
        {
            try
            {
                var decompressed = CUE4Parse.Compression.Compression.Decompress(groupData, checked((int) entry.UncompressedSize), candidate);
                compressionMethod = candidate;
                return decompressed;
            }
            catch (Exception e)
            {
                lastException = e;
            }
        }

        throw new InvalidDataException(
            $"Could not determine shader-group compression method (compressed={entry.CompressedSize}, uncompressed={entry.UncompressedSize})",
            lastException);
    }

    private static CompressionMethod[] GetCompressionCandidates(ReadOnlySpan<byte> data)
    {
        var likely = data.Length >= 4 && data[0] == 0x28 && data[1] == 0xB5 && data[2] == 0x2F && data[3] == 0xFD
            ? CompressionMethod.Zstd
            : data.Length > 0 && data[0] is 0x78 or 0x58
                ? CompressionMethod.Zlib
                : data.Length > 0 && data[0] == 0x8C
                    ? CompressionMethod.Oodle
                    : CompressionMethod.LZ4;

        var candidates = new[] { CompressionMethod.Zlib, CompressionMethod.Zstd, CompressionMethod.LZ4, CompressionMethod.Oodle };
        Array.Sort(candidates, (left, right) => (left == likely ? 0 : 1).CompareTo(right == likely ? 0 : 1));
        return candidates;
    }
}

public sealed class FResolvedIoStoreShaderMapCode(
    int shaderMapIndex,
    FSHAHash shaderMapHash,
    CompressionMethod? compressionMethod,
    FResolvedIoStoreShaderCode[] shaders)
{
    public readonly int ShaderMapIndex = shaderMapIndex;
    public readonly FSHAHash ShaderMapHash = shaderMapHash;
    public readonly CompressionMethod? CompressionMethod = compressionMethod;
    public readonly FResolvedIoStoreShaderCode[] Shaders = shaders;
}

public sealed class FResolvedIoStoreShaderCode(
    uint shaderIndex,
    FSHAHash shaderHash,
    EShaderFrequency frequency,
    uint shaderGroupIndex,
    uint uncompressedOffsetInGroup,
    byte[] code)
{
    public readonly uint ShaderIndex = shaderIndex;
    public readonly FSHAHash ShaderHash = shaderHash;
    public readonly EShaderFrequency Frequency = frequency;
    public readonly uint ShaderGroupIndex = shaderGroupIndex;
    public readonly uint UncompressedOffsetInGroup = uncompressedOffsetInGroup;
    public readonly byte[] Code = code;
}

[StructLayout(LayoutKind.Sequential, Pack = 4)]
public readonly struct FIoStoreShaderMapEntry
{
    public readonly uint ShaderIndicesOffset;
    public readonly uint NumShaders;

    public FIoStoreShaderMapEntry(uint shaderIndicesOffset, uint numShaders)
    {
        ShaderIndicesOffset = shaderIndicesOffset;
        NumShaders = numShaders;
    }
}

[StructLayout(LayoutKind.Sequential, Pack = 4)]
public readonly struct FIoStoreShaderCodeEntry
{
    public EShaderFrequency Frequency => (EShaderFrequency) (Packed & 0xFUL);
    public uint ShaderGroupIndex => (uint)((Packed >> 4) & 0x3FFFFFFFUL);
    public uint UncompressedOffsetInGroup => (uint)((Packed >> 34) & 0x3FFFFFFFUL);

    private readonly ulong Packed;

    public FIoStoreShaderCodeEntry(EShaderFrequency frequency, uint shaderGroupIndex, uint uncompressedOffsetInGroup)
    {
        if (shaderGroupIndex > 0x3FFFFFFF) throw new ArgumentOutOfRangeException(nameof(shaderGroupIndex));
        if (uncompressedOffsetInGroup > 0x3FFFFFFF) throw new ArgumentOutOfRangeException(nameof(uncompressedOffsetInGroup));

        Packed = ((ulong) frequency & 0xFUL)
                 | (((ulong) shaderGroupIndex & 0x3FFFFFFFUL) << 4)
                 | (((ulong) uncompressedOffsetInGroup & 0x3FFFFFFFUL) << 34);
    }
}

[StructLayout(LayoutKind.Sequential, Pack = 4)]
public readonly struct FIoStoreShaderGroupEntry
{
    public readonly uint ShaderIndicesOffset;
    public readonly uint NumShaders;
    public readonly uint UncompressedSize;
    public readonly uint CompressedSize;

    public FIoStoreShaderGroupEntry(uint shaderIndicesOffset, uint numShaders, uint uncompressedSize, uint compressedSize)
    {
        ShaderIndicesOffset = shaderIndicesOffset;
        NumShaders = numShaders;
        UncompressedSize = uncompressedSize;
        CompressedSize = compressedSize;
    }
}
