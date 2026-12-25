using System.Collections;
using System.Runtime.CompilerServices;
using System.Text;
using CUE4Parse.UE4.Assets.Exports.Material;
using CUE4Parse.UE4.Exceptions;
using CUE4Parse.UE4.Objects.UObject;
using CUE4Parse.UE4.Versions;
using CUE4Parse.Utils;

namespace CUE4Parse.UE4.Readers;

public struct FFrozenMemoryImagePtr
{
    private const ulong TypeIndexMask = ((1UL << 23) - 1UL) << 1;

    public readonly ulong _packed;
    public readonly bool IsFrozen;
    public readonly long OffsetFromThis;
    public readonly int TypeIndex = -1;

    public FFrozenMemoryImagePtr(FMemoryImageArchive Ar)
    {
        var startPos = Ar.Position;
        _packed = Ar.Read<ulong>();
        IsFrozen = (_packed & 1) != 0;

        if (!IsFrozen)
        {
            OffsetFromThis = 0;
            return;
        }

        if (Ar.Game >= GAME_UE5_0 && !Ar.UseLegacyFrozenPtrs)
        {
            OffsetFromThis = (long) _packed >> 24;
            TypeIndex = (int) ((_packed & TypeIndexMask) >> 1) - 1;
        }
        else
        {
            OffsetFromThis = (long) (int) (uint) _packed >> 1;
            TypeIndex = (int) (_packed >> 32) - 1;
        }

        if (startPos + OffsetFromThis < 0 || startPos + OffsetFromThis >= Ar.Length)
        {
            var offset32 = (long) (int) (uint) _packed >> 1;
            var masked31 = OffsetFromThis & 0x7FFFFFFFL;
            var ue5Offset = (long) _packed >> 24;
            var low40Offset = ((long) _packed << 24) >> 25;

            if (offset32 != 0 && startPos + offset32 >= 0 && startPos + offset32 < Ar.Length)
            {
                OffsetFromThis = offset32;
                TypeIndex = (int) (_packed >> 32) - 1;
            }
            else if (masked31 != 0 && startPos + masked31 >= 0 && startPos + masked31 < Ar.Length)
            {
                OffsetFromThis = masked31;
                TypeIndex = (int) (_packed >> 32) - 1;
            }
            else if (ue5Offset != 0 && startPos + ue5Offset >= 0 && startPos + ue5Offset < Ar.Length)
            {
                OffsetFromThis = ue5Offset;
                TypeIndex = (int) ((_packed & TypeIndexMask) >> 1) - 1;
            }
            else if (low40Offset != 0 && startPos + low40Offset >= 0 && startPos + low40Offset < Ar.Length)
            {
                OffsetFromThis = low40Offset;
                TypeIndex = (int) ((long) _packed >> 40) - 1;
            }
        }
    }
}

public class FMemoryImageArchive : FArchive
{
    public readonly FArchive InnerArchive;
    public IReadOnlyDictionary<int, (FName, bool)>? Names;
    public FPointerTableBase? PointerTable;
    public bool UseLegacyFrozenPtrs { get; init; }
    private readonly int ArrayAlign = 4;

    public FMemoryImageArchive(FArchive Ar) : base(Ar.Versions)
    {
        InnerArchive = Ar;
    }

    public FMemoryImageArchive(FArchive Ar, int arrayAlign) : base(Ar.Versions)
    {
        InnerArchive = Ar;
        ArrayAlign = arrayAlign;
    }

    public override int Read(byte[] buffer, int offset, int count)
        => InnerArchive.Read(buffer, offset, count);

    public override long Seek(long offset, SeekOrigin origin)
        => InnerArchive.Seek(offset, origin);

    public override bool CanSeek => InnerArchive.CanSeek;
    public override long Length => InnerArchive.Length;

    public override long Position
    {
        [MethodImpl(MethodImplOptions.AggressiveInlining)]
        get => InnerArchive.Position;
        [MethodImpl(MethodImplOptions.AggressiveInlining)]
        set => InnerArchive.Position = value;
    }

    public override string Name => InnerArchive.Name;

    public override T Read<T>()
    {
        var size = Unsafe.SizeOf<T>();
        if (Position < 0 || Position + size > Length)
            throw new ParserException(this, $"Read<{typeof(T).Name}> out of bounds at {Position}/{Length}");
        return InnerArchive.Read<T>();
    }

    public override byte[] ReadBytes(int length)
    {
        if (length < 0 || Position < 0 || Position + length > Length)
            throw new ParserException(this, $"ReadBytes({length}) out of bounds at {Position}/{Length}");
        return InnerArchive.ReadBytes(length);
    }

    public override unsafe void Serialize(byte* ptr, int length)
        => InnerArchive.Serialize(ptr, length);

    public override T[] ReadArray<T>(int length)
    {
        var elemSize = Unsafe.SizeOf<T>();
        if (length < 0 || Position < 0 || Position + (long) length * elemSize > Length)
            throw new ParserException(this, $"ReadArray<{typeof(T).Name}>({length}) out of bounds at {Position}/{Length}");
        return InnerArchive.ReadArray<T>(length);
    }

    public override void ReadArray<T>(T[] array)
        => InnerArchive.ReadArray(array);

    public override T[] ReadArray<T>()
    {
        var initialPos = Position;
        var dataPtr = new FFrozenMemoryImagePtr(this);
        var arrayNum = Read<int>();
        var arrayMax = Read<int>();
        if (arrayNum != arrayMax || arrayNum < 0)
        {
            throw new ParserException(this, $"Num ({arrayNum}) != Max ({arrayMax})");
        }
        if (arrayNum == 0)
        {
            return [];
        }

        var targetPos = initialPos + dataPtr.OffsetFromThis;
        var elemSize = Unsafe.SizeOf<T>();
        if (targetPos < 0 || targetPos + (long) arrayNum * elemSize > Length)
        {
            throw new ParserException(this, $"Array target {targetPos} (count {arrayNum} x {elemSize}) outside archive length {Length}");
        }

        var continuePos = Position;
        Position = targetPos;
        var data = InnerArchive.ReadArray<T>(arrayNum);
        Position = continuePos;
        return data;
    }

    public override T[] ReadArray<T>(Func<T> getter)
    {
        var initialPos = Position;
        var dataPtr = new FFrozenMemoryImagePtr(this);
        var arrayNum = Read<int>();
        var arrayMax = Read<int>();
        if (arrayNum != arrayMax || arrayNum < 0 || arrayNum > 65536)
        {
            throw new ParserException(this, $"Num ({arrayNum}) != Max ({arrayMax})");
        }
        if (arrayNum == 0)
        {
            return [];
        }

        var targetPos = initialPos + dataPtr.OffsetFromThis;
        if (targetPos < 0 || targetPos >= Length)
        {
            throw new ParserException(this, $"Array target {targetPos} outside archive length {Length}");
        }

        var continuePos = Position;
        Position = targetPos;
        var data = new T[arrayNum];
        for (int i = 0; i < data.Length; i++)
        {
            data[i] = getter();
            Position = Position.Align(ArrayAlign);
        }
        Position = continuePos;
        return data;
    }

    public T[] ReadArrayDI2<T>(Func<T> getter, bool alignDataStart = false)
    {
        var initialPos = Position;
        var dataPtr = new FFrozenMemoryImagePtr(this);

        var continuePos = Position;
        Position = initialPos + dataPtr.OffsetFromThis;
        var length = Read<ushort>();
        if (length == 0)
            return [];

        var data = new T[length];
        if (alignDataStart)
            Position = Position.Align(8);
        for (int i = 0; i < data.Length; i++)
        {
            data[i] = getter();
            Position = Position.Align(ArrayAlign);
        }
        Position = continuePos;
        return data;
    }

    public T[] ReadArray<T>(Func<T> getter, bool realignAfterElement)
    {
        var initialPos = Position;
        var dataPtr = new FFrozenMemoryImagePtr(this);
        var arrayNum = Read<int>();
        var arrayMax = Read<int>();
        if (arrayNum != arrayMax || arrayNum < 0 || arrayNum > 65536)
        {
            throw new ParserException(this, $"Num ({arrayNum}) != Max ({arrayMax})");
        }
        if (arrayNum == 0)
        {
            return [];
        }

        var targetPos = initialPos + dataPtr.OffsetFromThis;
        if (targetPos < 0 || targetPos >= Length)
        {
            throw new ParserException(this, $"Array target {targetPos} outside archive length {Length}");
        }

        var continuePos = Position;
        Position = targetPos;
        var data = new T[arrayNum];
        for (int i = 0; i < data.Length; i++)
        {
            data[i] = getter();
            if (realignAfterElement)
                Position = Position.Align(ArrayAlign);
        }
        Position = continuePos;
        return data;
    }

    public T[] ReadArrayOfPtrs<T>(Func<T> getter)
    {
        var initialPos = Position;
        var dataPtr = new FFrozenMemoryImagePtr(this);
        var arrayNum = Read<int>();
        var arrayMax = Read<int>();
        if (arrayNum != arrayMax || arrayNum < 0 || arrayNum > 65536)
        {
            throw new ParserException(this, $"Num ({arrayNum}) != Max ({arrayMax})");
        }
        if (arrayNum == 0)
        {
            return [];
        }

        var listPos = initialPos + dataPtr.OffsetFromThis;
        if (listPos < 0 || listPos + (long) arrayNum * 8 > Length)
        {
            throw new ParserException(this, $"PtrArray listPos {listPos} (count {arrayNum}) outside archive length {Length}");
        }

        var continuePos = Position;
        Position = listPos;
        var data = new T[arrayNum];
        for (int i = 0; i < data.Length; i++)
        {
            var entryPtrPos = Position;
            var entryPtr = new FFrozenMemoryImagePtr(this);
            var targetPos = entryPtrPos + entryPtr.OffsetFromThis;
            if (targetPos < 0 || targetPos >= Length)
                throw new ParserException(this, $"PtrArray entry[{i}] target {targetPos} outside archive length {Length}");

            Position = targetPos;
            data[i] = getter();
            Position = (entryPtrPos + 8).Align(8);
        }
        Position = continuePos;
        return data;
    }

    public int[] ReadHashTable()
    {
        var initialPos = Position;
        var hashPtr = new FFrozenMemoryImagePtr(this);
        var nextIndexPtr = new FFrozenMemoryImagePtr(this);
        var hashMask = Read<uint>();
        var indexSize = Read<uint>();

        return [];
    }

    public override string ReadFString()
    {
        var initialPos = Position;
        var dataPtr = new FFrozenMemoryImagePtr(this);
        var arrayNum = Read<int>();
        var arrayMax = Read<int>();
        if (arrayNum != arrayMax || arrayNum < 0 || arrayNum > 16384)
        {
            throw new ParserException(this, $"Num ({arrayNum}) != Max ({arrayMax})");
        }
        if (arrayNum <= 1)
        {
            return string.Empty;
        }

        var targetPos = initialPos + dataPtr.OffsetFromThis;
        if (targetPos < 0 || targetPos + arrayNum * 2 > Length)
        {
            throw new ParserException(this, $"FString target {targetPos} (len {arrayNum}) outside archive length {Length}");
        }

        var continuePos = Position;
        Position = targetPos;
        var ucs2Bytes = ReadBytes(arrayNum * 2);
        Position = continuePos;
#if !NO_STRING_NULL_TERMINATION_VALIDATION
        if (ucs2Bytes[^1] != 0 || ucs2Bytes[^2] != 0)
        {
            throw new ParserException(this, "Serialized FString is not null terminated");
        }
#endif
        return Encoding.Unicode.GetString(ucs2Bytes, 0, ucs2Bytes.Length - 2);
    }

    public override object Clone() => new FMemoryImageArchive((FArchive) InnerArchive.Clone());

    public IEnumerable<(KeyType, ValueType)> ReadTMap<KeyType, ValueType>(Func<KeyType> keyGetter, Func<ValueType> valueGetter, int keyStructSize, int valueStructSize) where KeyType : notnull
    {
        var pairs = ReadTSet(() => (keyGetter(), valueGetter()), (keyStructSize + valueStructSize).Align(8));
        return pairs;
    }

    public IEnumerable<ElementType> ReadTSet<ElementType>(Func<ElementType> elementGetter, int elementStructSize)
    {
        var elements = ReadTSparseArray(elementGetter, elementStructSize + 4 + 4);
        Position += 8 + 4;
        return elements;
    }

    public IEnumerable<ElementType> ReadTSparseArray<ElementType>(Func<ElementType> elementGetter, int elementStructSize)
    {
        var initialPos = Position;
        var dataPtr = new FFrozenMemoryImagePtr(this);
        var dataNum = Read<int>();
        var dataMax = Read<int>();
        var allocationFlags = ReadTBitArray();
        Position += 4 + 4;
        if (dataNum == 0)
        {
            return new List<ElementType>();
        }

        var continuePos = Position;
        Position = initialPos + dataPtr.OffsetFromThis;
        var data = new List<ElementType>(dataNum);
        for (var i = 0; i < dataNum; ++i)
        {
            var start = Position;
            if (allocationFlags[i])
            {
                data.Add(elementGetter());
            }
            Position = start + elementStructSize;
        }

        Position = continuePos;
        return data;
    }

    public BitArray ReadTBitArray()
    {
        var initialPos = Position;
        var dataPtr = new FFrozenMemoryImagePtr(this);
        var numBits = Read<int>();
        var maxBits = Read<int>();
        if (numBits == 0)
        {
            return new BitArray(0);
        }

        var continuePos = Position;
        Position = initialPos + dataPtr.OffsetFromThis;
        var data = InnerArchive.ReadArray<int>(numBits.DivideAndRoundUp(32));
        Position = continuePos;
        return new BitArray(data) { Length = numBits };
    }

    public override FName ReadFName()
    {
        if (Names != null && Names.TryGetValue((int) Position, out (FName name, bool bIsScriptName) name))
        {
            Position += name.bIsScriptName ? 12 : 8;
            return name.name;
        }
        Position += 12;
        return default;
    }

    public EMaterialParameterType ReadMaterialParameterType()
    {
        var value = Read<byte>();
        return Game switch
        {
            >= GAME_UE5_7 => (EMaterialParameterType) value,
            >= GAME_UE5_5 => value switch
            {
                9 => EMaterialParameterType.StaticComponentMask,
                _ => (EMaterialParameterType) value,
            },
            >= GAME_UE5_2 => value switch
            {
                4 => EMaterialParameterType.Font,
                5 => EMaterialParameterType.RuntimeVirtualTexture,
                6 => EMaterialParameterType.SparseVolumeTexture,
                7 => EMaterialParameterType.StaticSwitch,
                8 => EMaterialParameterType.StaticComponentMask,
                _ => (EMaterialParameterType) value,
            },
            _ => value switch
            {
                4 => EMaterialParameterType.Font,
                5 => EMaterialParameterType.RuntimeVirtualTexture,
                6 => EMaterialParameterType.StaticSwitch,
                7 => EMaterialParameterType.StaticComponentMask,
                _ => (EMaterialParameterType) value,
            }
        };
    }

    public FMaterialUniformPreshaderHeader ReadMaterialUniformPreshaderHeader()
    {
        if (Game >= GAME_UE5_8)
            return new FMaterialUniformPreshaderHeader_5_8(this);
        if (Game >= GAME_UE5_1)
            return ShaderMapLayout.Branch(this, "UES.Header58", 0, 1) == 1
                ? new FMaterialUniformPreshaderHeader_5_8(this)
                : new FMaterialUniformPreshaderHeader_5_1(this);
        if (Game >= GAME_UE5_0)
            return new FMaterialUniformPreshaderHeader_5_0(this);
        return new FMaterialUniformPreshaderHeader(this);
    }
}
