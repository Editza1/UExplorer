using System.Buffers.Binary;

namespace UExplorer.Rendering;

public enum ENativeShaderStage { Unknown = -1, Pixel = 0, Vertex = 1, Geometry = 2, Hull = 3, Domain = 4, Compute = 5 }

public enum ENativeBytecodeKind { Unknown, Dxbc, Dxil }

/// <summary>
/// Finds the DXBC container inside an Unreal shader code blob. UE prefixes / suffixes the native bytecode with its own
/// data (packed resource counts, uniform buffer names, optional data with a trailing size), so instead of parsing every
/// engine version's layout we scan for the container magic and validate its declared size and chunk table.
/// DXIL (SM6) is wrapped in the same container, so this also detects D3D12-only shaders.
/// </summary>
public readonly record struct DxbcContainer(int Offset, int Length, ENativeBytecodeKind Kind, ENativeShaderStage Stage, int MajorVersion, int MinorVersion)
{
    private const uint Magic = 0x43425844; // 'DXBC'

    public ReadOnlyMemory<byte> Slice(byte[] code) => code.AsMemory(Offset, Length);

    public static bool TryFind(ReadOnlySpan<byte> code, out DxbcContainer container)
    {
        container = default;
        for (var i = 0; i + 32 <= code.Length; i++)
        {
            if (BinaryPrimitives.ReadUInt32LittleEndian(code[i..]) != Magic) continue;

            var size = BinaryPrimitives.ReadUInt32LittleEndian(code[(i + 24)..]);
            var chunkCount = BinaryPrimitives.ReadUInt32LittleEndian(code[(i + 28)..]);
            if (size < 32 || i + (long) size > code.Length || chunkCount is 0 or > 64) continue;

            var blob = code.Slice(i, (int) size);
            if (!TryReadProgram(blob, chunkCount, out var kind, out var stage, out var major, out var minor)) continue;

            container = new DxbcContainer(i, (int) size, kind, stage, major, minor);
            return true;
        }

        return false;
    }

    private static bool TryReadProgram(ReadOnlySpan<byte> blob, uint chunkCount, out ENativeBytecodeKind kind, out ENativeShaderStage stage, out int major, out int minor)
    {
        kind = ENativeBytecodeKind.Unknown;
        stage = ENativeShaderStage.Unknown;
        major = minor = 0;

        for (var c = 0; c < chunkCount; c++)
        {
            var offsetPos = 32 + c * 4;
            if (offsetPos + 4 > blob.Length) return false;
            var chunkOffset = (int) BinaryPrimitives.ReadUInt32LittleEndian(blob[offsetPos..]);
            if (chunkOffset < 0 || chunkOffset + 12 > blob.Length) return false;

            var fourCC = BinaryPrimitives.ReadUInt32LittleEndian(blob[chunkOffset..]);
            var data = blob[(chunkOffset + 8)..];
            switch (fourCC)
            {
                case 0x52444853: // 'SHDR' (SM4)
                case 0x58454853: // 'SHEX' (SM5)
                    kind = ENativeBytecodeKind.Dxbc;
                    break;
                case 0x4C495844: // 'DXIL' (SM6)
                    kind = ENativeBytecodeKind.Dxil;
                    break;
                default:
                    continue;
            }

            // both start with a version token: minor(4) | major(4) | ... | program type(16)
            var token = BinaryPrimitives.ReadUInt32LittleEndian(data);
            minor = (int) (token & 0xF);
            major = (int) ((token >> 4) & 0xF);
            var type = (int) (token >> 16);
            stage = type is >= 0 and <= 5 ? (ENativeShaderStage) type : ENativeShaderStage.Unknown;
            return true;
        }

        return false;
    }

    public readonly record struct DxbcSignatureElement(
        string SemanticName,
        uint SemanticIndex,
        uint SystemValueType,
        uint ComponentType,
        uint Register,
        byte Mask,
        byte ReadWriteMask,
        uint Stream = 0);

    public static bool TryReadSignatures(
        ReadOnlySpan<byte> blob,
        out DxbcSignatureElement[] inputs,
        out DxbcSignatureElement[] outputs)
    {
        inputs = [];
        outputs = [];

        if (blob.Length < 32)
            return false;

        if (blob[0] != (byte)'D' ||
            blob[1] != (byte)'X' ||
            blob[2] != (byte)'B' ||
            blob[3] != (byte)'C')
        {
            if (!TryFind(blob, out var container))
                return false;
            blob = blob.Slice(container.Offset, container.Length);
        }

        var chunkCount = BinaryPrimitives.ReadUInt32LittleEndian(blob[28..]);
        if (chunkCount == 0 || chunkCount > 256 || 32 + (long)chunkCount * 4 > blob.Length)
            return false;

        for (var i = 0; i < chunkCount; i++)
        {
            var chunkOffset = (int)BinaryPrimitives.ReadUInt32LittleEndian(blob[(32 + i * 4)..]);
            if (chunkOffset < 32 || chunkOffset + 8 > blob.Length)
                continue;

            var fourCC = BinaryPrimitives.ReadUInt32LittleEndian(blob[chunkOffset..]);
            var chunkSize = (int)BinaryPrimitives.ReadUInt32LittleEndian(blob[(chunkOffset + 4)..]);
            if (chunkSize < 8 || chunkOffset + 8L + chunkSize > blob.Length)
                continue;

            var data = blob.Slice(chunkOffset + 8, chunkSize);
            switch (fourCC)
            {
                case 0x4E475349: // 'ISGN'
                    inputs = ParseSignatureChunk(data, isExtended: false);
                    break;
                case 0x31475349: // 'ISG1'
                    inputs = ParseSignatureChunk(data, isExtended: true);
                    break;
                case 0x4E47534F: // 'OSGN'
                    outputs = ParseSignatureChunk(data, isExtended: false);
                    break;
                case 0x3147534F: // 'OSG1'
                    outputs = ParseSignatureChunk(data, isExtended: true);
                    break;
            }
        }

        return inputs.Length > 0 || outputs.Length > 0;
    }

    private static DxbcSignatureElement[] ParseSignatureChunk(ReadOnlySpan<byte> data, bool isExtended)
    {
        if (data.Length < 8)
            return [];

        var elementCount = (int)BinaryPrimitives.ReadUInt32LittleEndian(data[0..]);
        var stride = isExtended ? 32 : 24;
        if (elementCount <= 0 || elementCount > 512 || 8 + (long)elementCount * stride > data.Length)
            return [];

        var result = new DxbcSignatureElement[elementCount];
        for (var i = 0; i < elementCount; i++)
        {
            var rec = data.Slice(8 + i * stride, stride);
            uint stream = 0;
            int o = 0;
            if (isExtended)
            {
                stream = BinaryPrimitives.ReadUInt32LittleEndian(rec[0..]);
                o = 4;
            }

            var nameOffset = (int)BinaryPrimitives.ReadUInt32LittleEndian(rec[o..]);
            var semanticIndex = BinaryPrimitives.ReadUInt32LittleEndian(rec[(o + 4)..]);
            var systemValueType = BinaryPrimitives.ReadUInt32LittleEndian(rec[(o + 8)..]);
            var componentType = BinaryPrimitives.ReadUInt32LittleEndian(rec[(o + 12)..]);
            var register = BinaryPrimitives.ReadUInt32LittleEndian(rec[(o + 16)..]);
            var mask = rec[o + 20];
            var readWriteMask = rec[o + 21];

            var semanticName = string.Empty;
            if (nameOffset >= 8 && nameOffset < data.Length)
            {
                var tail = data[nameOffset..];
                var nul = tail.IndexOf((byte)0);
                var len = nul >= 0 ? nul : tail.Length;
                semanticName = global::System.Text.Encoding.ASCII.GetString(tail[..len]);
            }

            result[i] = new DxbcSignatureElement(
                semanticName,
                semanticIndex,
                systemValueType,
                componentType,
                register,
                mask,
                readWriteMask,
                stream);
        }

        return result;
    }
}
