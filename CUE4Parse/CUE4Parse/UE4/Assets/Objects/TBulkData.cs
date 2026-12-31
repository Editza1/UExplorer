using System.Buffers;
using System.Buffers.Binary;
using System.Diagnostics.CodeAnalysis;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using CUE4Parse.GameTypes.DFHO.Assets.Objects;
using CUE4Parse.FileProvider.Objects;
using CUE4Parse.FileProvider.Vfs;
using CUE4Parse.UE4.Assets;
using CUE4Parse.UE4.Assets.Readers;
using CUE4Parse.UE4.Assets.Utils;
using CUE4Parse.UE4.Exceptions;
using CUE4Parse.UE4.IO;
using CUE4Parse.UE4.IO.Objects;
using CUE4Parse.UE4.Objects.Core.Misc;
using CUE4Parse.UE4.Readers;
using Newtonsoft.Json;
using static CUE4Parse.UE4.Assets.Objects.EBulkDataFlags;

namespace CUE4Parse.UE4.Assets.Objects;

[JsonConverter(typeof(TBulkDataConverter))]
public abstract class TBulkData<T> where T: struct
{

    public FByteBulkDataHeader Header { get; init; }
    public EBulkDataFlags BulkDataFlags => Header.BulkDataFlags;

    public T[]? Data => _data?.Value;
    protected Lazy<T[]?>? _data { get; init; }

    protected FAssetArchive? _savedAr { get; init; }
    protected string? _savedTfc { get; init; }
    protected long _dataPosition { get; init; }

    protected TBulkData() { }

    protected TBulkData(T[] data)
    {
        _data = new Lazy<T[]?>(data);
    }

    protected TBulkData(Lazy<T[]?> data)
    {
        _data = data;
    }

    protected TBulkData(FAssetArchive ar, string tfc)
        : this(ar)
    {
        _savedAr = ar;
        _savedTfc = tfc;
    }

    protected TBulkData(FAssetArchive Ar)
    {
        Header = new FByteBulkDataHeader(Ar);
        if (Header.SizeOnDisk == 0 || BulkDataFlags.HasFlag(BULKDATA_Unused))
        {
            _data = new Lazy<T[]?>(() => []);
            return;
        }

        _dataPosition = Ar.Position;
        _savedAr = Ar;

        if (Ar.Game >= GAME_UE4_0 && (BulkDataFlags.HasFlag(BULKDATA_ForceInlinePayload) || BulkDataFlags is BULKDATA_LazyLoadable or BULKDATA_None))
        {
            Ar.Position += Header.SizeOnDisk;
        }

        _data = new Lazy<T[]?>(() => ReadBulkDataInto(out var data) ? data : null);
    }

    /// <summary>
    /// Returns the size of the bulk data in bytes.
    /// </summary>
    [MethodImpl(MethodImplOptions.AggressiveInlining)]
    public virtual int GetDataSize() => Header.ElementCount * Unsafe.SizeOf<T>();

    /// <summary>
    /// Reads bulk data once without storing it in this instance.
    /// If data is already cached, optionally returns a copy of a cached data.
    /// </summary>
    public T[]? ReadDataOnce(bool returnCachedData = true)
    {
        if (_data is { IsValueCreated: true })
        {
            var cached = _data.Value;
            if (cached is null) return null;

            return returnCachedData ? cached : (T[]) cached.Clone();
        }

        return ReadBulkDataInto(out var data) ? data : null;
    }

    /// <summary>
    /// DDS-export-only bulk read that retries missing IoStore sidecar payloads by package/chunk id.
    /// This does not alter the normal Data/ReadDataOnce path used by PNG, TGA, JPEG, preview, etc.
    /// It exists for raw DDS export where every serialized cooked mip must be retrieved if present.
    /// </summary>
    public T[]? ReadDataOnceForDds(bool returnCachedData = true)
    {
        // Reuse a successfully cached payload, but deliberately retry a cached null. A null is common
        // when preview decoding touched an optional mip before the DDS exporter asked for it.
        if (_data is { IsValueCreated: true } && _data.Value is { } cached)
            return returnCachedData ? cached : (T[]) cached.Clone();

        return ReadBulkDataIntoCore(out var data, allowCookedIndexPayloadLookup: true) ? data : null;
    }

    protected virtual bool ReadBulkDataInto(out T[] data) =>
        ReadBulkDataIntoCore(out data, allowCookedIndexPayloadLookup: false);

    private bool ReadBulkDataIntoCore(out T[] data, bool allowCookedIndexPayloadLookup)
    {
        data = [];
        if (_savedAr is null)
            return false;

        if (!GetBulkArchive(out var archive, out var position, allowCookedIndexPayloadLookup))
        {
            return false;
        }

        var bulkData = ArrayPool<byte>.Shared.Rent((int) Header.SizeOnDisk);
        Array.Clear(bulkData, 0, (int) Header.SizeOnDisk);
        var read = archive.ReadAt(position, bulkData, 0, (int) Header.SizeOnDisk);
        if (read != Header.SizeOnDisk)
        {
            Log.Warning("Read {read} bytes, expected {sizeOnDisk}", read, Header.SizeOnDisk);
        }

        using var dataAr = new FByteArchive("", bulkData, Header.SizeOnDisk, _savedAr.Versions);
        if (BulkDataFlags.HasFlag(BULKDATA_SerializeCompressedZLIB))
        {
            data = new T[Header.ElementCount];
            var dest = MemoryMarshal.AsBytes(data.AsSpan());
            dataAr.SerializeCompressedNew(dest, GetDataSize(), "Zlib", ECompressionFlags.COMPRESS_NoFlags, false, out _);
        }
        else if (BulkDataFlags.HasFlag(BULKDATA_CompressedLZO))
        {
            data = new T[Header.ElementCount];
            var dest = MemoryMarshal.AsBytes(data.AsSpan());
            dataAr.SerializeCompressedNew(dest, GetDataSize(), "LZO", ECompressionFlags.COMPRESS_NoFlags, false, out _);
        }
        else
        {
            data = dataAr.ReadArray<T>(Header.ElementCount);
        }

        ArrayPool<byte>.Shared.Return(bulkData);
        return true;
    }

    protected bool GetBulkArchive([NotNullWhen(true)] out FAssetArchive? archive, out long position, bool allowCookedIndexPayloadLookup = false)
    {
        archive = _savedAr;
        position = _dataPosition;
        if (archive is null)
            return false;

        if (BulkDataFlags.HasFlag(BULKDATA_ForceInlinePayload))
        {
            if (_savedAr.Game < GAME_UE4_0) position = Header.OffsetInFile;
        }
        else if (archive.Game is GAME_DeltaForce && FDeltaForceBulkData.IsUHD(Header))
        {
            return FDeltaForceBulkData.TryGetArchive(archive, Header, out archive, out position);
        }
        else if (BulkDataFlags.HasFlag(BULKDATA_OptionalPayload))
        {

            if (!TryGetBulkPayload(archive, PayloadType.UPTNL, out var uptnlAr, allowCookedIndexPayloadLookup))
            {
#if DEBUG
                Log.Debug("Failed to load bulk data in {CookedIndex}.uptnl file (Optional Payload) (flags={BulkDataFlags}, pos={HeaderOffsetInFile}, size={HeaderSizeOnDisk}))", Header.CookedIndex, BulkDataFlags, Header.OffsetInFile, Header.SizeOnDisk);
#endif
                return false;
            }

            archive = uptnlAr;
            position = uptnlAr.Length == Header.SizeOnDisk ? 0 : Header.OffsetInFile;
        }
        else if (BulkDataFlags.HasFlag(BULKDATA_PayloadInSeperateFile | BULKDATA_MemoryMappedPayload))
        {
            if (!TryGetBulkPayload(archive, PayloadType.MUBULK, out var mubulkAr, allowCookedIndexPayloadLookup))
            {
#if DEBUG
                Log.Debug("Failed to load bulk data in {CookedIndex}.m.ubulk file (Payload In Separate File) (flags={BulkDataFlags}, pos={HeaderOffsetInFile}, size={HeaderSizeOnDisk}))", Header.CookedIndex, BulkDataFlags, Header.OffsetInFile, Header.SizeOnDisk);
#endif
                return false;
            }

            archive = mubulkAr;
            position = mubulkAr.Length == Header.SizeOnDisk ? 0 : Header.OffsetInFile;
        }
        else if (BulkDataFlags.HasFlag(BULKDATA_PayloadInSeperateFile))
        {
            if (!TryGetBulkPayload(archive, PayloadType.UBULK, out var ubulkAr, allowCookedIndexPayloadLookup))
            {
#if DEBUG
                Log.Debug("Failed to load bulk data in {CookedIndex}.ubulk file (Payload In Separate File) (flags={BulkDataFlags}, pos={HeaderOffsetInFile}, size={HeaderSizeOnDisk}))", Header.CookedIndex, BulkDataFlags, Header.OffsetInFile, Header.SizeOnDisk);
#endif
                return false;
            }

            archive = ubulkAr;
            position = ubulkAr.Length == Header.SizeOnDisk ? 0 : Header.OffsetInFile;
        }
        else if (BulkDataFlags.HasFlag(BULKDATA_PayloadAtEndOfFile) && archive.Game < GAME_UE4_0) // basically a BULKDATA_PayloadInSeperateFile
        {
            if (_savedTfc is null)
            {
#if DEBUG
                Log.Debug("Failed unsupported, Can't find payload (Payload In Separate File) (flags={BulkDataFlags}, pos={HeaderOffsetInFile}, size={HeaderSizeOnDisk}))", BulkDataFlags, Header.OffsetInFile, Header.SizeOnDisk);
#endif
                return false; // This is some very stupid stuff. You need to get the outermost export, get its ObjectName, and then load that .upk
            }

            if (!_savedAr.Owner.Provider.TextureCachePaths.TryGetValue(_savedTfc, out var tfcPath))
            {
#if DEBUG
                Log.Debug("Failed {TFC} is missing, Can't find payload (Payload In Separate File) (flags={BulkDataFlags}, pos={HeaderOffsetInFile}, size={HeaderSizeOnDisk}))", _savedTfc, BulkDataFlags, Header.OffsetInFile, Header.SizeOnDisk);
#endif
                return false;
            }

            // TFC files are huge so jump to the payload offset and create an archive of the payload.
            var bytes = new byte[Header.SizeOnDisk];
            using var fs = File.OpenRead(tfcPath);
            fs.Seek(Header.OffsetInFile, SeekOrigin.Begin);
            fs.ReadExactly(bytes);
            archive = new FAssetArchive(new FByteArchive("TFC Payload", bytes, _savedAr.Versions), _savedAr.Owner);
            position = 0;
        }
        else if (BulkDataFlags.HasFlag(BULKDATA_PayloadAtEndOfFile))
        {
            if (Header.OffsetInFile + Header.SizeOnDisk > archive.Length)
                throw new ParserException(archive, $"Failed to read PayloadAtEndOfFile, {Header.OffsetInFile} is out of range");

            // stored in same file, but at different position
            // save archive position
            position = Header.OffsetInFile;
        }
        else if (BulkDataFlags.HasFlag(BULKDATA_LazyLoadable) || BulkDataFlags.HasFlag(BULKDATA_None))
        {
            //
        }

        return true;
    }

    private bool TryGetBulkPayload(
        FAssetArchive Ar,
        PayloadType type,
        [MaybeNullWhen(false)] out FAssetArchive payloadAr,
        bool allowCookedIndexPayloadLookup = false)
    {
        payloadAr = null!;

        if (allowCookedIndexPayloadLookup)
        {
            Log.Information(
                "[DDS OptionalMip Diagnostic] Begin payload lookup: archive={Archive}; payloadType={PayloadType}; " +
                "flags={BulkFlags}; sizeOnDisk={SizeOnDisk}; offset=0x{Offset:X}; cookedIndex={CookedIndex}; " +
                "ownerType={OwnerType}; providerType={ProviderType}",
                Ar.Name, type, BulkDataFlags, Header.SizeOnDisk, Header.OffsetInFile, Header.CookedIndex.Value,
                Ar.Owner?.GetType().Name ?? "<null>", Ar.Owner?.Provider?.GetType().Name ?? "<null>");
        }

        if (Header.CookedIndex.IsDefault)
        {
            if (type is PayloadType.MUBULK && Ar.Owner?.Provider is IVfsFileProvider vfsFileProvider)
            {
                var path = Path.ChangeExtension(Ar.Name, ".m.ubulk");
                if (vfsFileProvider.TryGetGameFile(path, out var file) && file.TryCreateReader(out var reader, Header))
                    payloadAr = new FAssetArchive(reader, Ar.Owner);
            }
            else
            {
                Ar.TryGetPayload(type, out payloadAr, Header);
            }
        }
        else if (Ar.Owner?.Provider is IVfsFileProvider vfsFileProvider)
        {
            var path = Path.ChangeExtension(Ar.Name, $"{Header.CookedIndex}.{type.ToString().ToLowerInvariant()}");
            if (vfsFileProvider.TryGetGameFile(path, out var file) && file.TryCreateReader(out var reader, Header))
                payloadAr = new FAssetArchive(reader, Ar.Owner);
        }

        if (payloadAr is not null)
        {
            if (allowCookedIndexPayloadLookup)
                Log.Information("[DDS OptionalMip Diagnostic] Standard payload lookup succeeded: payloadArchive={PayloadArchive}; length={Length}", payloadAr.Name, payloadAr.Length);
            return true;
        }

        if (!allowCookedIndexPayloadLookup || Ar.Owner?.Provider is not { } provider)
            return false;

        Log.Information("[DDS OptionalMip Diagnostic] Standard payload lookup missed; trying provider/indexed and direct IoStore TOC fallbacks");

        // First retain CUE4Parse's ordinary cooked-index lookup. This catches payloads which have a
        // directory-index entry and therefore exist as GameFile objects.
        GameFile? ownerFile = null;
        if (!provider.TryGetGameFile(Ar.Name, out ownerFile) &&
            Ar.Owner is IoPackage ioPackage && provider is IVfsFileProvider ioProvider)
        {
            ioProvider.FilesById.TryGetValue(FPackageId.FromName(ioPackage.Name), out ownerFile);
        }

        if (ownerFile is not null)
        {
            if (ownerFile is FIoStoreEntry ownerIoEntry)
            {
                var ownerChunk = ownerIoEntry.ChunkId;
                Log.Information(
                    "[DDS OptionalMip Diagnostic] Owner file resolved: path={OwnerPath}; reader={Reader}; readOrder={ReadOrder}; " +
                    "packageId=0x{PackageId:X16}; chunkIndex={ChunkIndex}; rawChunkIndex=0x{RawChunkIndex:X4}; " +
                    "chunkType={ChunkType}; extension={Extension}",
                    ownerFile.Path, ownerIoEntry.IoStoreReader.Path, ownerIoEntry.IoStoreReader.ReadOrder, ownerChunk.ChunkId,
                    BinaryPrimitives.ReverseEndianness(ownerChunk._chunkIndex), ownerChunk._chunkIndex, ownerChunk.ChunkType,
                    ownerChunk.GetExtension(ownerIoEntry.IoStoreReader));
            }
            else
            {
                Log.Information("[DDS OptionalMip Diagnostic] Owner file resolved but is not IoStore: path={OwnerPath}; type={OwnerFileType}", ownerFile.Path, ownerFile.GetType().Name);
            }

            provider.Files.FindPayloads(ownerFile, out _, out var ubulks, out var uptnls, cookedIndexLookup: true);
            IReadOnlyList<GameFile> candidates = type switch
            {
                PayloadType.UPTNL => uptnls,
                PayloadType.UBULK => ubulks,
                _ => []
            };

            Log.Information(
                "[DDS OptionalMip Diagnostic] Indexed payload lookup returned {CandidateCount} candidate(s) for {PayloadType}",
                candidates.Count, type);

            for (var candidateIndex = 0; candidateIndex < candidates.Count; candidateIndex++)
            {
                var candidate = candidates[candidateIndex];
                if (candidate is FIoStoreEntry candidateIo)
                {
                    var chunk = candidateIo.ChunkId;
                    Log.Information(
                        "[DDS OptionalMip Diagnostic] Indexed candidate {CandidateIndex}: path={Path}; reader={Reader}; " +
                        "packageId=0x{PackageId:X16}; chunkIndex={ChunkIndex}; rawChunkIndex=0x{RawChunkIndex:X4}; " +
                        "chunkGroup={ChunkGroup}; chunkType={ChunkType}; extension={Extension}; size={Size}",
                        candidateIndex, candidate.Path, candidateIo.IoStoreReader.Path, chunk.ChunkId,
                        BinaryPrimitives.ReverseEndianness(chunk._chunkIndex), chunk._chunkIndex, chunk._padding, chunk.ChunkType,
                        chunk.GetExtension(candidateIo.IoStoreReader), candidate.Size);
                }
                else
                {
                    Log.Information(
                        "[DDS OptionalMip Diagnostic] Indexed candidate {CandidateIndex}: path={Path}; type={CandidateType}; size={Size}",
                        candidateIndex, candidate.Path, candidate.GetType().Name, candidate.Size);
                }
            }

            if (candidates.Count > 0)
            {
                // UE5 CreateBulkDataIoChunkId stores FBulkDataCookedIndex in the one-byte chunk-group
                // field (FIoChunkId byte 10 / CUE4Parse's _padding), not in the 16-bit chunk index.
                // Prefer an exact group + byte-size match and then the normal multi-output index 0.
                var wantedChunkGroup = Header.CookedIndex.Value;
                var matching = candidates
                    .OfType<FIoStoreEntry>()
                    .Where(io => io.ChunkId._padding == wantedChunkGroup && io.Size == Header.SizeOnDisk)
                    .OrderBy(io => BinaryPrimitives.ReverseEndianness(io.ChunkId._chunkIndex) == 0 ? 0 : 1)
                    .ToArray();

                if (matching.Length == 1 && matching[0].TryCreateReader(out var reader, Header))
                {
                    payloadAr = new FAssetArchive(reader, Ar.Owner);
                    Log.Information(
                        "[DDS OptionalMip Diagnostic] Indexed cooked-group lookup succeeded: payload={Payload}; chunkGroup={ChunkGroup}; length={Length}",
                        matching[0].Path, wantedChunkGroup, payloadAr.Length);
                    return true;
                }

                Log.Information(
                    "[DDS OptionalMip Diagnostic] Indexed candidates existed, but exact chunkGroup={ChunkGroup} + size={SizeOnDisk} produced {MatchCount} candidate(s)",
                    wantedChunkGroup, Header.SizeOnDisk, matching.Length);
            }
        }

        // Fortnite optional/streaming bulk chunks are not guaranteed to have directory-index entries.
        // In that case they never appear in FileProviderDictionary/FindPayloads at all even though the
        // chunk is present in the mounted .utoc. DDS exact-mip export therefore performs a strict TOC
        // scan using the owning package id + cooked chunk-group + payload extension/size.
        if (Ar.Owner?.Provider is IVfsFileProvider mountedProvider &&
            TryGetNonIndexedIoStorePayload(Ar, mountedProvider, ownerFile, type, out payloadAr))
        {
            Log.Information("[DDS OptionalMip Diagnostic] Direct IoStore TOC fallback succeeded: payloadArchive={PayloadArchive}; length={Length}", payloadAr.Name, payloadAr.Length);
            return true;
        }

        Log.Warning("[DDS OptionalMip Diagnostic] All payload lookup strategies failed for archive={Archive}; payloadType={PayloadType}; cookedIndex={CookedIndex}", Ar.Name, type, Header.CookedIndex.Value);
        return false;
    }

    /// <summary>
    /// DDS-only fallback for IoStore bulk chunks which exist in the TOC but are absent from the
    /// directory index. This deliberately does not register/expose the chunk as a normal GameFile.
    /// </summary>
    private bool TryGetNonIndexedIoStorePayload(
        FAssetArchive Ar,
        IVfsFileProvider provider,
        GameFile? ownerFile,
        PayloadType type,
        [MaybeNullWhen(false)] out FAssetArchive payloadAr)
    {
        payloadAr = null!;

        FIoStoreEntry? ownerEntry = ownerFile as FIoStoreEntry;
        var packageIdFromOwnerEntry = ownerEntry?.ChunkId.ChunkId;
        ulong? packageIdFromIoPackage = Ar.Owner is IoPackage ioPackage
            ? FPackageId.FromName(ioPackage.Name).id
            : null;

        ulong packageId;
        if (packageIdFromOwnerEntry is { } ownerPackageId)
        {
            packageId = ownerPackageId;
        }
        else if (packageIdFromIoPackage is { } calculatedPackageId)
        {
            packageId = calculatedPackageId;
        }
        else
        {
            Log.Warning("[DDS OptionalMip Diagnostic] Direct TOC scan cannot derive an owning package id");
            return false;
        }

        var wantedExtension = type switch
        {
            PayloadType.UPTNL => "uptnl",
            PayloadType.UBULK => "ubulk",
            PayloadType.MUBULK => "m.ubulk",
            _ => null
        };
        if (wantedExtension is null)
        {
            Log.Warning("[DDS OptionalMip Diagnostic] Direct TOC scan has no extension mapping for payload type {PayloadType}", type);
            return false;
        }

        // UE5 bulk-data chunk ids use the one-byte chunk-group field for FBulkDataCookedIndex.
        // CUE4Parse exposes that byte as FIoChunkId._padding. The 16-bit _chunkIndex is instead the
        // separate multi-output index and is normally zero for texture bulk data.
        var wantedChunkGroup = Header.CookedIndex.Value;
        var mountedReaders = provider.MountedVfs.OfType<IoStoreReader>().ToArray();

        Log.Information(
            "[DDS OptionalMip Diagnostic] Direct TOC scan target: packageId=0x{PackageId:X16}; " +
            "packageIdFromOwnerEntry={OwnerPackageId}; packageIdFromIoPackage={IoPackageId}; " +
            "cookedIndex/chunkGroup={ChunkGroup}; extension={Extension}; sizeOnDisk={SizeOnDisk}; " +
            "mountedIoStoreReaders={ReaderCount}",
            packageId,
            packageIdFromOwnerEntry is { } ownerId ? $"0x{ownerId:X16}" : "<none>",
            packageIdFromIoPackage is { } ioId ? $"0x{ioId:X16}" : "<none>",
            wantedChunkGroup, wantedExtension, Header.SizeOnDisk, mountedReaders.Length);

        if (packageIdFromOwnerEntry is { } entryId && packageIdFromIoPackage is { } calculatedId && entryId != calculatedId)
        {
            Log.Warning(
                "[DDS OptionalMip Diagnostic] PACKAGE-ID MISMATCH: owner entry=0x{OwnerPackageId:X16}, name-derived IoPackage id=0x{IoPackageId:X16}",
                entryId, calculatedId);
        }

        foreach (var mountedReader in mountedReaders.OrderByDescending(reader => reader.ReadOrder))
        {
            Log.Information(
                "[DDS OptionalMip Diagnostic] Mounted IoStore reader: reader={Reader}; readOrder={ReadOrder}; " +
                "tocEntries={TocEntries}; hasDirectoryIndex={HasDirectoryIndex}; game={Game}",
                mountedReader.Path, mountedReader.ReadOrder, mountedReader.TocResource.Header.TocEntryCount,
                mountedReader.HasDirectoryIndex, mountedReader.Game);
        }

        // Prefer the container that supplied the package, then containers with the same read order
        // (common for paired optional containers), then newer patch containers.
        var readers = mountedReaders
            .OrderByDescending(reader => ReferenceEquals(reader, ownerEntry?.IoStoreReader))
            .ThenByDescending(reader => ownerEntry is not null && reader.ReadOrder == ownerEntry.IoStoreReader.ReadOrder)
            .ThenByDescending(reader => reader.ReadOrder)
            .ToArray();

        var totalSamePackageChunks = 0;
        var totalSamePackagePayloadType = 0;
        var totalSamePackageSameGroup = 0;
        var totalExactCandidates = 0;
        var totalSizeMatchesForPackageAndType = 0;
        var loggedCandidates = 0;
        const int maxCandidateLogs = 80;

        foreach (var ioReader in readers)
        {
            var chunkIds = ioReader.TocResource.ChunkIds;
            var readerSamePackage = 0;
            var readerPayloadType = 0;
            var readerSameGroup = 0;
            var readerSizeMatches = 0;

            for (var tocIndex = 0; tocIndex < chunkIds.Length; tocIndex++)
            {
                ref readonly var chunkId = ref chunkIds[tocIndex];
                if (chunkId.ChunkId != packageId)
                    continue;

                totalSamePackageChunks++;
                readerSamePackage++;

                var decodedChunkIndex = BinaryPrimitives.ReverseEndianness(chunkId._chunkIndex);
                var extension = chunkId.GetExtension(ioReader);
                var offsetLength = ioReader.TocResource.ChunkOffsetLengths[tocIndex];
                var samePayloadType = extension.Equals(wantedExtension, StringComparison.OrdinalIgnoreCase);
                var sameGroup = chunkId._padding == wantedChunkGroup;
                var sameSize = offsetLength.Length == Header.SizeOnDisk;

                if (samePayloadType)
                {
                    totalSamePackagePayloadType++;
                    readerPayloadType++;
                }
                if (sameGroup)
                {
                    totalSamePackageSameGroup++;
                    readerSameGroup++;
                }
                if (samePayloadType && sameSize)
                {
                    totalSizeMatchesForPackageAndType++;
                    readerSizeMatches++;
                }
                if (samePayloadType && sameGroup && sameSize)
                    totalExactCandidates++;

                // Log every chunk for the owning package (bounded). This is intentionally verbose in the diagnostic/fix branch;
                // it lets us see whether the correct payload exists under a different index/type/size.
                if (loggedCandidates < maxCandidateLogs)
                {
                    Log.Information(
                        "[DDS OptionalMip Diagnostic] TOC package candidate: reader={Reader}; readOrder={ReadOrder}; " +
                        "tocIndex={TocIndex}; packageId=0x{PackageId:X16}; chunkIndex={ChunkIndex}; " +
                        "rawChunkIndex=0x{RawChunkIndex:X4}; chunkGroup={ChunkGroup}; chunkType={ChunkType}; extension={Extension}; " +
                        "offset={Offset}; size={Size}; sameGroup={SameGroup}; sameType={SameType}; sameSize={SameSize}",
                        ioReader.Path, ioReader.ReadOrder, tocIndex, chunkId.ChunkId, decodedChunkIndex,
                        chunkId._chunkIndex, chunkId._padding, chunkId.ChunkType, extension, offsetLength.Offset, offsetLength.Length,
                        sameGroup, samePayloadType, sameSize);
                    loggedCandidates++;
                }

                if (!sameGroup || !samePayloadType || !sameSize)
                    continue;

                Log.Information(
                    "[DDS OptionalMip Diagnostic] Exact TOC candidate found in reader={Reader} at tocIndex={TocIndex}; attempting payload reader creation",
                    ioReader.Path, tocIndex);

                var payloadEntry = new FIoStoreEntry(ioReader, (uint) tocIndex);
                if (!payloadEntry.TryCreateReader(out var reader, Header))
                {
                    Log.Warning(
                        "[DDS OptionalMip Diagnostic] Exact TOC candidate could not create a reader: reader={Reader}; tocIndex={TocIndex}; entrySize={EntrySize}",
                        ioReader.Path, tocIndex, payloadEntry.Size);
                    continue;
                }

                payloadAr = new FAssetArchive(reader, Ar.Owner);
                Log.Information(
                    "[DDS OptionalMip Diagnostic] Exact TOC candidate opened successfully: archive={Archive}; length={Length}",
                    payloadAr.Name, payloadAr.Length);
                return true;
            }

            if (readerSamePackage > 0)
            {
                Log.Information(
                    "[DDS OptionalMip Diagnostic] Reader summary: reader={Reader}; readOrder={ReadOrder}; " +
                    "samePackageChunks={SamePackageChunks}; desiredTypeChunks={DesiredTypeChunks}; " +
                    "sameGroupChunks={SameGroupChunks}; desiredTypeAndSizeMatches={SizeMatches}",
                    ioReader.Path, ioReader.ReadOrder, readerSamePackage, readerPayloadType, readerSameGroup, readerSizeMatches);
            }
        }

        Log.Warning(
            "[DDS OptionalMip Diagnostic] Direct TOC scan found no usable exact payload. " +
            "samePackageChunks={SamePackageChunks}; desiredTypeChunks={DesiredTypeChunks}; sameGroupChunks={SameGroupChunks}; " +
            "exactCandidates={ExactCandidates}; desiredTypeAndSizeMatches={SizeMatches}; loggedCandidates={LoggedCandidates}",
            totalSamePackageChunks, totalSamePackagePayloadType, totalSamePackageSameGroup,
            totalExactCandidates, totalSizeMatchesForPackageAndType, loggedCandidates);

        // Diagnostic-only broad search: if our package-id association is wrong, a payload with the exact
        // expected type and byte size may still be visible elsewhere in the mounted TOCs. Never use one
        // of these automatically; merely log a bounded set so the next fix can be evidence-based.
        var broadSizeMatchCount = 0;
        const int maxBroadSizeMatchLogs = 40;
        foreach (var ioReader in readers)
        {
            var chunkIds = ioReader.TocResource.ChunkIds;
            for (var tocIndex = 0; tocIndex < chunkIds.Length; tocIndex++)
            {
                ref readonly var chunkId = ref chunkIds[tocIndex];
                var offsetLength = ioReader.TocResource.ChunkOffsetLengths[tocIndex];
                if (offsetLength.Length != Header.SizeOnDisk)
                    continue;
                var extension = chunkId.GetExtension(ioReader);
                if (!extension.Equals(wantedExtension, StringComparison.OrdinalIgnoreCase))
                    continue;

                broadSizeMatchCount++;
                if (broadSizeMatchCount <= maxBroadSizeMatchLogs)
                {
                    Log.Information(
                        "[DDS OptionalMip Diagnostic] BROAD size/type candidate: reader={Reader}; readOrder={ReadOrder}; " +
                        "tocIndex={TocIndex}; packageId=0x{PackageId:X16}; chunkIndex={ChunkIndex}; " +
                        "rawChunkIndex=0x{RawChunkIndex:X4}; chunkGroup={ChunkGroup}; chunkType={ChunkType}; extension={Extension}; size={Size}; " +
                        "matchesTargetPackage={MatchesTargetPackage}",
                        ioReader.Path, ioReader.ReadOrder, tocIndex, chunkId.ChunkId,
                        BinaryPrimitives.ReverseEndianness(chunkId._chunkIndex), chunkId._chunkIndex, chunkId._padding,
                        chunkId.ChunkType, extension, offsetLength.Length, chunkId.ChunkId == packageId);
                }
            }
        }

        Log.Information(
            "[DDS OptionalMip Diagnostic] Broad type+size search found {BroadSizeMatchCount} {Extension} chunk(s) of exactly {SizeOnDisk} bytes across mounted IoStore TOCs (logged up to {MaxLogged})",
            broadSizeMatchCount, wantedExtension, Header.SizeOnDisk, maxBroadSizeMatchLogs);

        if (totalSamePackagePayloadType == 0)
        {
            Log.Warning(
                "[DDS OptionalMip Diagnostic] No {Extension} chunk exists for packageId=0x{PackageId:X16} in any currently mounted IoStore TOC. " +
                "This strongly suggests the optional/on-demand container holding the mip is not mounted, or the package id differs.",
                wantedExtension, packageId);
        }
        else if (totalExactCandidates == 0 && totalSizeMatchesForPackageAndType > 0)
        {
            Log.Warning(
                "[DDS OptionalMip Diagnostic] A {Extension} chunk with the expected byte size exists for this package, but its chunkGroup differs from cookedIndex={CookedIndex}. " +
                "The candidate lines above should reveal the actual chunk group.",
                wantedExtension, Header.CookedIndex.Value);
        }
        else if (totalSamePackageSameGroup > 0 && totalExactCandidates == 0)
        {
            Log.Warning(
                "[DDS OptionalMip Diagnostic] The requested cooked chunk group exists for this package, but under a different IoStore chunk type/extension or byte size. " +
                "The candidate lines above should reveal which variant Fortnite used.");
        }

        return false;
    }
}
