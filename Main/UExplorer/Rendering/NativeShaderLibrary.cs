using CUE4Parse.Compression;
using CUE4Parse.FileProvider;
using CUE4Parse.FileProvider.Vfs;
using CUE4Parse.UE4.IO;
using CUE4Parse.UE4.IO.Objects;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Readers;
using CUE4Parse.UE4.Shaders;
using Serilog;

namespace UExplorer.Rendering;

/// <summary>
/// Indexes every cooked shader library (*.ushaderbytecode) the provider can see, so a material shader map that was
/// cooked with shared shader code (only a ResourceHash stored in the package) can be resolved to its actual bytecode.
/// Supports the pak layout (archive version 2, code stored after the header) and the I/O Store layout (version 1,
/// code stored in separate, group-compressed ShaderCode chunks).
/// </summary>
public sealed class NativeShaderLibrary
{
    private static readonly Lock _instanceLock = new();
    private static NativeShaderLibrary? _instance;
    private static IFileProvider? _instanceProvider;

    public static NativeShaderLibrary For(IFileProvider provider)
    {
        lock (_instanceLock)
        {
            if (_instance is null || !ReferenceEquals(_instanceProvider, provider))
            {
                _instance = new NativeShaderLibrary(provider);
                _instanceProvider = provider;
            }
            return _instance;
        }
    }

    private readonly IFileProvider _provider;
    private readonly Lazy<List<Archive>> _archives;
    private readonly Lazy<Dictionary<FSHAHash, (Archive Archive, int MapIndex)>> _maps;
    private readonly Lazy<Dictionary<FSHAHash, (Archive Archive, int ShaderIndex)>> _directShaders;

    public IReadOnlyList<string> LibraryNames => _archives.Value.Select(x => x.Name).ToList();

    private NativeShaderLibrary(IFileProvider provider)
    {
        _provider = provider;
        _archives = new Lazy<List<Archive>>(LoadArchives);
        _maps = new Lazy<Dictionary<FSHAHash, (Archive, int)>>(() =>
        {
            var maps = new Dictionary<FSHAHash, (Archive, int)>();
            foreach (var archive in _archives.Value)
            {
                for (var i = 0; i < archive.ShaderMapHashes.Length; i++)
                    maps.TryAdd(archive.ShaderMapHashes[i], (archive, i));
            }
            return maps;
        });
        _directShaders = new Lazy<Dictionary<FSHAHash, (Archive, int)>>(() =>
        {
            var shaders = new Dictionary<FSHAHash, (Archive, int)>();
            foreach (var archive in _archives.Value)
            {
                for (var i = 0; i < archive.LegacyShaderHashes.Length; i++)
                    shaders.TryAdd(archive.LegacyShaderHashes[i], (archive, i));
            }
            return shaders;
        });
    }

    /// <summary>Looks up a single shader by its output SHA1 hash (used by UE 4.19–4.24 shader libraries).</summary>
    public bool TryGetShaderByHash(FSHAHash outputHash, out byte[]? code, out string libraryName)
    {
        if (!_directShaders.Value.TryGetValue(outputHash, out var found))
        {
            code = null;
            libraryName = string.Empty;
            return false;
        }
        code = found.Archive.LoadShader(found.ShaderIndex);
        libraryName = found.Archive.Name;
        return code is not null;
    }

    /// <summary>Returns the shader entry indices of a shader map, ordered by FShader.ResourceIndex.</summary>
    public bool TryGetShaderMap(FSHAHash resourceHash, out Func<int, byte[]?> loadByResourceIndex, out int shaderCount, out string libraryName)
    {
        if (!_maps.Value.TryGetValue(resourceHash, out var found))
        {
            loadByResourceIndex = _ => null;
            shaderCount = 0;
            libraryName = string.Empty;
            return false;
        }

        var (archive, mapIndex) = found;
        var (offset, count) = archive.GetMapRange(mapIndex);
        shaderCount = (int) count;
        libraryName = archive.Name;
        loadByResourceIndex = resourceIndex => resourceIndex >= 0 && resourceIndex < count
            ? archive.LoadShader((int) archive.ShaderIndices[offset + resourceIndex])
            : null;
        return true;
    }

    private List<Archive> LoadArchives()
    {
        var archives = new List<Archive>();
        foreach (var (path, file) in _provider.Files)
        {
            if (!path.EndsWith(".ushaderbytecode", StringComparison.OrdinalIgnoreCase)) continue;
            try
            {
                var data = _provider.SaveAsset(file);
                var Ar = new FByteArchive(path, data, _provider.Versions);
                var version = Ar.Read<uint>();
                if (TryParseLegacyArchive(data, version, out var legacyHashes, out var legacyEntries, out var legacyCodeBase))
                {
                    archives.Add(new Archive(this, path, data, legacyCodeBase, legacyHashes, legacyEntries));
                    Log.Information("Indexed legacy shader library {Path} (v{Version}, {Count} shaders)", path, version, legacyHashes.Length);
                    continue;
                }

                var isIoStore = version == 1 && Ar.Game >= CUE4Parse.UE4.Versions.EGame.GAME_UE5_0;

                FRHIShaderLibrary header = version == 2 || Ar.Game == CUE4Parse.UE4.Versions.EGame.GAME_ArenaBreakoutMobile
                    ? new FSerializedShaderArchive(Ar)
                    : isIoStore ? new FIoStoreShaderCodeArchive(Ar) : throw new NotSupportedException($"shader archive version {version}");

                archives.Add(new Archive(this, path, data, (int) Ar.Position, header));
                Log.Information("Indexed shader library {Path}", path);
            }
            catch (Exception e)
            {
                Log.Warning(e, "Failed to index shader library {Path}", path);
            }
        }

        if (archives.Count == 0) Log.Warning("No shader libraries (*.ushaderbytecode) were found, materials cooked with shared shader code cannot be resolved");
        return archives;
    }

    private byte[]? ReadIoChunk(FIoChunkId chunkId)
    {
        if (_provider is not IVfsFileProvider vfs) return null;
        foreach (var reader in vfs.MountedVfs)
        {
            if (reader is IoStoreReader io && io.TryResolve(chunkId, out _))
                return io.Read(chunkId);
        }
        return null;
    }

    internal static byte[] Decompress(byte[] compressed, int uncompressedSize)
    {
        if (compressed.Length == uncompressedSize) return compressed;

        // UE5 defaults to Oodle, UE4.2x shipped LZ4, very old titles used Zlib
        foreach (var method in (ReadOnlySpan<CompressionMethod>) [CompressionMethod.Oodle, CompressionMethod.LZ4, CompressionMethod.Zlib])
        {
            try
            {
                return Compression.Decompress(compressed, uncompressedSize, method);
            }
            catch
            {
                // try the next codec
            }
        }
        throw new InvalidDataException("Shader code could not be decompressed with Oodle, LZ4 or Zlib");
    }

    /// <summary>
    /// Parses pre-4.25 flat shader code libraries:
    ///   - v1 (UE 4.19–4.23): {20B FSHAHash, u64 Offset, u32 Size, u32 UncompressedSize, u8 Frequency} (37 bytes/entry)
    ///   - v2 (UE 4.24):      {20B FSHAHash, u32 Size, u32 UncompressedSize, u8 Frequency} (29 bytes/entry, contiguous blobs)
    /// Distinguishes UE 4.24 v2 from UE 4.25+ FSerializedShaderArchive v2 by verifying exact trailing byte length.
    /// </summary>
    private static bool TryParseLegacyArchive(
        byte[] data,
        uint version,
        out FSHAHash[] hashes,
        out FShaderCodeEntry[] entries,
        out int codeBase)
    {
        hashes = [];
        entries = [];
        codeBase = 0;
        if (data.Length < 8) return false;

        // UE 4.18 headerless v0: {u32 Count} followed by Count * {20B FSHAHash, u64 Offset, u32 Size, u32 UncompressedSize, u8 Frequency} (37 bytes/entry)
        if (version is not (1 or 2))
        {
            var count0 = (int) version;
            if (count0 <= 0) return false;
            var tableEnd0 = 4L + (long) count0 * 37;
            if (tableEnd0 > data.Length) return false;
            var tmpHashes0 = new FSHAHash[count0];
            var tmpEntries0 = new FShaderCodeEntry[count0];
            long maxEnd0 = 0;
            for (var i = 0; i < count0; i++)
            {
                var o = 4 + i * 37;
                var off0 = BitConverter.ToUInt64(data, o + 20);
                var sz0 = BitConverter.ToUInt32(data, o + 28);
                var usz0 = BitConverter.ToUInt32(data, o + 32);
                var freq0 = data[o + 36];
                if (freq0 > 15 || sz0 == 0 || usz0 < sz0) return false;
                var end0 = (long) off0 + sz0;
                if (end0 > maxEnd0) maxEnd0 = end0;
                if (tableEnd0 + end0 > data.Length) return false;
                tmpHashes0[i] = new FSHAHash(data.AsSpan(o, 20).ToArray());
                tmpEntries0[i] = MakeShaderCodeEntry(off0, sz0, usz0, freq0);
            }
            if (tableEnd0 + maxEnd0 != data.Length) return false;
            hashes = tmpHashes0;
            entries = tmpEntries0;
            codeBase = (int) tableEnd0;
            return true;
        }

        var count = BitConverter.ToInt32(data, 4);
        if (count <= 0) return false;

        var entrySize = version == 1 ? 37 : 29;
        var tableEnd = 8L + (long) count * entrySize;
        if (tableEnd > data.Length) return false;

        var tmpHashes = new FSHAHash[count];
        var tmpEntries = new FShaderCodeEntry[count];
        long cursor = 0;
        long maxEnd = 0;

        for (var i = 0; i < count; i++)
        {
            var o = 8 + i * entrySize;
            ulong offset;
            uint size;
            uint uncompressedSize;
            byte freq;
            if (version == 1)
            {
                offset = BitConverter.ToUInt64(data, o + 20);
                size = BitConverter.ToUInt32(data, o + 28);
                uncompressedSize = BitConverter.ToUInt32(data, o + 32);
                freq = data[o + 36];
            }
            else
            {
                offset = (ulong) cursor;
                size = BitConverter.ToUInt32(data, o + 20);
                uncompressedSize = BitConverter.ToUInt32(data, o + 24);
                freq = data[o + 28];
                cursor += size;
            }

            if (freq > 15 || size == 0 || uncompressedSize < size) return false;
            var end = (long) offset + size;
            if (end > maxEnd) maxEnd = end;
            if (tableEnd + end > data.Length) return false;

            tmpHashes[i] = new FSHAHash(data.AsSpan(o, 20).ToArray());
            tmpEntries[i] = MakeShaderCodeEntry(offset, size, uncompressedSize, freq);
        }

        if (tableEnd + maxEnd != data.Length) return false;

        hashes = tmpHashes;
        entries = tmpEntries;
        codeBase = (int) tableEnd;
        return true;
    }

    private static FShaderCodeEntry MakeShaderCodeEntry(ulong offset, uint size, uint uncompressedSize, byte frequency)
    {
        var raw = new byte[17];
        BitConverter.TryWriteBytes(raw.AsSpan(0, 8), offset);
        BitConverter.TryWriteBytes(raw.AsSpan(8, 4), size);
        BitConverter.TryWriteBytes(raw.AsSpan(12, 4), uncompressedSize);
        raw[16] = frequency;
        return System.Runtime.InteropServices.MemoryMarshal.Read<FShaderCodeEntry>(raw);
    }

    private sealed class Archive
    {
        private readonly NativeShaderLibrary _owner;
        private readonly byte[] _data;
        private readonly int _codeBase;
        private readonly FRHIShaderLibrary? _header;
        private readonly FShaderCodeEntry[]? _legacyEntries;

        public string Name { get; }
        public FSHAHash[] ShaderMapHashes { get; }
        public FSHAHash[] LegacyShaderHashes { get; }
        public uint[] ShaderIndices { get; }

        private readonly Dictionary<int, byte[]> _groupCache = [];
        private readonly Lock _lock = new();

        public Archive(NativeShaderLibrary owner, string name, byte[] data, int codeBase, FRHIShaderLibrary header)
        {
            _owner = owner;
            Name = name;
            _data = data;
            _codeBase = codeBase;
            _header = header;
            ShaderMapHashes = header switch
            {
                FSerializedShaderArchive pak => pak.ShaderMapHashes,
                FIoStoreShaderCodeArchive io => io.ShaderMapHashes,
                _ => []
            };
            LegacyShaderHashes = [];
            ShaderIndices = header switch
            {
                FSerializedShaderArchive pak => pak.ShaderIndices,
                FIoStoreShaderCodeArchive io => io.ShaderIndices,
                _ => []
            };
        }

        public Archive(NativeShaderLibrary owner, string name, byte[] data, int codeBase, FSHAHash[] legacyHashes, FShaderCodeEntry[] legacyEntries)
        {
            _owner = owner;
            Name = name;
            _data = data;
            _codeBase = codeBase;
            LegacyShaderHashes = legacyHashes;
            _legacyEntries = legacyEntries;
            ShaderMapHashes = [];
            ShaderIndices = [];
        }

        public (uint Offset, uint Count) GetMapRange(int mapIndex) => _header switch
        {
            FSerializedShaderArchive pak => (pak.ShaderMapEntries[mapIndex].ShaderIndicesOffset, pak.ShaderMapEntries[mapIndex].NumShaders),
            FIoStoreShaderCodeArchive io => (io.ShaderMapEntries[mapIndex].ShaderIndicesOffset, io.ShaderMapEntries[mapIndex].NumShaders),
            _ => (0, 0)
        };

        public byte[]? LoadShader(int shaderIndex)
        {
            try
            {
                if (_legacyEntries is not null)
                    return LoadEntry(_legacyEntries[shaderIndex]);
                return _header switch
                {
                    FSerializedShaderArchive pak => LoadEntry(pak.ShaderEntries[shaderIndex]),
                    FIoStoreShaderCodeArchive io => LoadIoStore(io, shaderIndex),
                    _ => null
                };
            }
            catch (Exception e)
            {
                Log.Warning(e, "Failed to load shader {Index} from {Library}", shaderIndex, Name);
                return null;
            }
        }

        private byte[] LoadEntry(FShaderCodeEntry entry)
        {
            var compressed = _data.AsSpan(_codeBase + (int) entry.Offset, (int) entry.Size).ToArray();
            return Decompress(compressed, (int) entry.UncompressedSize);
        }

        private byte[]? LoadIoStore(FIoStoreShaderCodeArchive io, int shaderIndex)
        {
            var entry = io.ShaderEntries[shaderIndex];
            var groupIndex = (int) entry.ShaderGroupIndex;
            var group = io.ShaderGroupEntries[groupIndex];

            byte[]? groupData;
            lock (_lock)
            {
                if (!_groupCache.TryGetValue(groupIndex, out groupData))
                {
                    var raw = _owner.ReadIoChunk(io.ShaderGroupIoHashes[groupIndex]);
                    if (raw is null) return null;
                    groupData = Decompress(raw.Length > group.CompressedSize ? raw[..(int) group.CompressedSize] : raw, (int) group.UncompressedSize);
                    if (_groupCache.Count > 256) _groupCache.Clear();
                    _groupCache[groupIndex] = groupData;
                }
            }

            // a shader's size is the distance to the next shader in the same group (or the group end)
            var start = entry.UncompressedOffsetInGroup;
            var end = group.UncompressedSize;
            for (var i = 0u; i < group.NumShaders; i++)
            {
                var other = io.ShaderEntries[io.ShaderIndices[group.ShaderIndicesOffset + i]].UncompressedOffsetInGroup;
                if (other > start && other < end) end = (uint) other;
            }

            return groupData.AsSpan((int) start, (int) (end - start)).ToArray();
        }
    }
}
