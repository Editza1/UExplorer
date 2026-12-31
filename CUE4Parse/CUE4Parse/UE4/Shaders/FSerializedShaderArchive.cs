using System.Runtime.InteropServices;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Readers;
using CUE4Parse.UE4.Versions;
using Newtonsoft.Json;

namespace CUE4Parse.UE4.Shaders;

[JsonConverter(typeof(FSerializedShaderArchiveConverter))]
public class FSerializedShaderArchive : FRHIShaderLibrary
{
    /** Hashes of all shadermaps in the library */
    public readonly FSHAHash[] ShaderMapHashes;
    /** Output hashes of all shaders in the library */
    public readonly FSHAHash[] ShaderHashes;
    /** An array of a shadermap descriptors. Each shadermap can reference an arbitrary number of shaders */
    public readonly FShaderMapEntry[] ShaderMapEntries;
    /** An array of all shaders descriptors, deduplicated */
    public readonly FShaderCodeEntry[] ShaderEntries;
    /** An array of entries for the bytes of shadercode that need to be preloaded for a shadermap.
      * Each shadermap has a range in this array, beginning of which is stored in FShaderMapEntry.FirstPreloadIndex. */
    public readonly FFileCachePreloadEntry[] PreloadEntries;
    /** Flat array of shaders referenced by all shadermaps. Each shadermap has a range in this array, beginning of which is
      * stored as ShaderIndicesOffset in the shadermap's descriptor (FShaderMapEntry). */
    public readonly uint[] ShaderIndices;

    // Early Fortnite serializes raw LZ4 blocks without a frame magic; validate embedded DXBC too.
    public static bool TryDecodeEarlyShader(byte[] source, int size, out byte[] decoded)
    {
        decoded = [];
        if (size is < 32 or > 128 * 1024 * 1024 || source.Length == size || source.Length == 0)
            return false;
        var buffer = new byte[size];
        if (K4os.Compression.LZ4.LZ4Codec.Decode(source, buffer) != size) return false;
        var span = buffer.AsSpan();
        var offset = span.IndexOf("DXBC"u8);
        if (offset < 0 || offset > size - 32) return false;
        var length = System.Buffers.Binary.BinaryPrimitives.ReadUInt32LittleEndian(span.Slice(offset + 24));
        var chunks = System.Buffers.Binary.BinaryPrimitives.ReadUInt32LittleEndian(span.Slice(offset + 28));
        if (length < 32 || length > size - offset || chunks == 0 || chunks > (length - 32) / 4) return false;
        for (var i = 0; i < chunks; ++i)
        {
            var start = System.Buffers.Binary.BinaryPrimitives.ReadUInt32LittleEndian(span.Slice(offset + 32 + 4 * i));
            if (start < 32 + 4 * chunks || start > length - 8) return false;
            var bytes = System.Buffers.Binary.BinaryPrimitives.ReadUInt32LittleEndian(span.Slice(offset + (int)start + 4));
            if (bytes > length - start - 8) return false;
        }
        decoded = buffer;
        return true;
    }

    public FSerializedShaderArchive(FArchive Ar)
    {
        ShaderMapHashes = Ar.Game >= GAME_UE5_8 ? Ar.ReadArray(() => new FSHAHash(Ar, 8)) : Ar.ReadArray(() => new FSHAHash(Ar));
        ShaderHashes = Ar.Game switch
        {
            GAME_MarvelRivals => Ar.ReadArray(() => new FSHAHash(Ar, 28)),
            >= GAME_UE5_8 => Ar.ReadArray(() => new FSHAHash(Ar, 8)),
            _ => Ar.ReadArray(() => new FSHAHash(Ar))
        };
        if (Ar.Game == GAME_MarvelRivals) Ar.Position += 4; // unknown
        ShaderMapEntries = Ar.ReadArray<FShaderMapEntry>();
        ShaderEntries = Ar.ReadArray<FShaderCodeEntry>();
        PreloadEntries = Ar.ReadArray<FFileCachePreloadEntry>();
        ShaderIndices = Ar.ReadArray<uint>();
    }
}

[StructLayout(LayoutKind.Sequential, Pack = 1)]
public readonly struct FShaderMapEntry
{
    public readonly uint ShaderIndicesOffset;
    public readonly uint NumShaders;
    public readonly uint FirstPreloadIndex;
    public readonly uint NumPreloadEntries;
}

[StructLayout(LayoutKind.Sequential, Pack = 1)]
public readonly struct FShaderCodeEntry
{
    public readonly ulong Offset;
    public readonly uint Size;
    public readonly uint UncompressedSize;
    public readonly byte Frequency;
}

[StructLayout(LayoutKind.Sequential, Pack = 1)]
public readonly struct FFileCachePreloadEntry
{
    public readonly long Offset;
    public readonly long Size;
}
