using System.Buffers.Binary;
using System.Text;

namespace ApolloIdentityd;

/// <summary>
/// Framed binary protocol between Apollo (C++) and this sidecar.
/// </summary>
internal enum MessageType : byte
{
    Hello = 1,
    HelloAck = 2,
    Create = 3,
    CreateResult = 4,
    State = 5,
    Destroy = 6,
    Feedback = 7,
    Error = 8,
}

/// <summary>
/// Encoding and decoding helpers for the sidecar protocol.
/// </summary>
internal static class Protocol
{
    public const ushort Version = 1;
    public const int MaxFrame = 8192;
    public const string PipeName = "apollo-identity-v1";

    /// <summary>
    /// Write one length-prefixed frame.
    /// </summary>
    public static void WriteFrame(Stream stream, MessageType type, ReadOnlySpan<byte> payload)
    {
        Span<byte> header = stackalloc byte[5];
        BinaryPrimitives.WriteInt32LittleEndian(header, payload.Length + 1);
        header[4] = (byte)type;
        stream.Write(header);
        if (!payload.IsEmpty)
        {
            stream.Write(payload);
        }
        stream.Flush();
    }

    /// <summary>
    /// Write one frame asynchronously. Used by the dedicated feedback writer
    /// so HIDMaestro's output callback never writes to the controller pipe.
    /// </summary>
    public static async ValueTask WriteFrameAsync(Stream stream,
                                                  MessageType type,
                                                  ReadOnlyMemory<byte> payload,
                                                  CancellationToken cancellationToken)
    {
        var header = new byte[5];
        BinaryPrimitives.WriteInt32LittleEndian(header, payload.Length + 1);
        header[4] = (byte)type;
        await stream.WriteAsync(header, cancellationToken).ConfigureAwait(false);
        if (!payload.IsEmpty)
        {
            await stream.WriteAsync(payload, cancellationToken).ConfigureAwait(false);
        }
        await stream.FlushAsync(cancellationToken).ConfigureAwait(false);
    }

    /// <summary>
    /// Read one length-prefixed frame.
    /// </summary>
    public static bool ReadFrame(Stream stream, out MessageType type, out byte[] payload)
    {
        type = default;
        payload = Array.Empty<byte>();

        var header = new byte[5];
        if (!ReadExact(stream, header, 0, header.Length))
        {
            return false;
        }

        var size = BinaryPrimitives.ReadInt32LittleEndian(header);
        if (size < 1 || size > MaxFrame)
        {
            return false;
        }

        type = (MessageType) header[4];
        payload = new byte[size - 1];
        return payload.Length == 0 || ReadExact(stream, payload, 0, payload.Length);
    }

    public static void WriteHelloAck(Stream stream)
    {
        Span<byte> payload = stackalloc byte[2];
        BinaryPrimitives.WriteUInt16LittleEndian(payload, Version);
        WriteFrame(stream, MessageType.HelloAck, payload);
    }

    public static ushort ReadHello(byte[] payload)
    {
        return payload.Length >= 2 ? BinaryPrimitives.ReadUInt16LittleEndian(payload) : (ushort) 0;
    }

    public static byte[] EncodeCreate(byte form, string profile, string identityKey)
    {
        using var stream = new MemoryStream();
        using var writer = new BinaryWriter(stream, Encoding.UTF8, leaveOpen: true);
        writer.Write(form);
        WriteString(writer, profile);
        WriteString(writer, identityKey);
        writer.Flush();
        return stream.ToArray();
    }

    public static (byte Form, string Profile, string IdentityKey) DecodeCreate(byte[] payload)
    {
        using var stream = new MemoryStream(payload);
        using var reader = new BinaryReader(stream, Encoding.UTF8, leaveOpen: true);
        var form = reader.ReadByte();
        var profile = ReadString(reader);
        var key = ReadString(reader);
        return (form, profile, key);
    }

    public static byte[] EncodeCreateResult(int status,
                                            ushort vendorId,
                                            ushort productId,
                                            string profile,
                                            string message)
    {
        using var stream = new MemoryStream();
        using var writer = new BinaryWriter(stream, Encoding.UTF8, leaveOpen: true);
        writer.Write(status);
        writer.Write(vendorId);
        writer.Write(productId);
        WriteString(writer, profile);
        WriteString(writer, message);
        writer.Flush();
        return stream.ToArray();
    }

    public static (int Status, ushort VendorId, ushort ProductId, string Profile, string Message)
        DecodeCreateResult(byte[] payload)
    {
        using var stream = new MemoryStream(payload);
        using var reader = new BinaryReader(stream, Encoding.UTF8, leaveOpen: true);
        var status = reader.ReadInt32();
        var vendorId = reader.ReadUInt16();
        var productId = reader.ReadUInt16();
        var profile = ReadString(reader);
        var message = ReadString(reader);
        return (status, vendorId, productId, profile, message);
    }

    public static byte[] EncodeState(uint buttons,
                                     byte leftTrigger,
                                     byte rightTrigger,
                                     short leftX,
                                     short leftY,
                                     short rightX,
                                     short rightY)
    {
        var payload = new byte[16];
        BinaryPrimitives.WriteUInt32LittleEndian(payload.AsSpan(0), buttons);
        payload[4] = leftTrigger;
        payload[5] = rightTrigger;
        BinaryPrimitives.WriteInt16LittleEndian(payload.AsSpan(6), leftX);
        BinaryPrimitives.WriteInt16LittleEndian(payload.AsSpan(8), leftY);
        BinaryPrimitives.WriteInt16LittleEndian(payload.AsSpan(10), rightX);
        BinaryPrimitives.WriteInt16LittleEndian(payload.AsSpan(12), rightY);
        return payload;
    }

    public static (uint Buttons, byte LeftTrigger, byte RightTrigger,
                   short LeftX, short LeftY, short RightX, short RightY)
        DecodeState(byte[] payload)
    {
        return (
            BinaryPrimitives.ReadUInt32LittleEndian(payload.AsSpan(0)),
            payload[4],
            payload[5],
            BinaryPrimitives.ReadInt16LittleEndian(payload.AsSpan(6)),
            BinaryPrimitives.ReadInt16LittleEndian(payload.AsSpan(8)),
            BinaryPrimitives.ReadInt16LittleEndian(payload.AsSpan(10)),
            BinaryPrimitives.ReadInt16LittleEndian(payload.AsSpan(12)));
    }

    public static byte[] EncodeFeedback(byte kind,
                                        ushort lowFrequency,
                                        ushort highFrequency,
                                        ushort leftTrigger,
                                        ushort rightTrigger,
                                        byte red,
                                        byte green,
                                        byte blue)
    {
        var payload = new byte[12];
        payload[0] = kind;
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(1), lowFrequency);
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(3), highFrequency);
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(5), leftTrigger);
        BinaryPrimitives.WriteUInt16LittleEndian(payload.AsSpan(7), rightTrigger);
        payload[9] = red;
        payload[10] = green;
        payload[11] = blue;
        return payload;
    }

    public static (byte Kind, ushort LowFrequency, ushort HighFrequency,
                   ushort LeftTrigger, ushort RightTrigger, byte Red, byte Green, byte Blue)
        DecodeFeedback(byte[] payload)
    {
        return (
            payload[0],
            BinaryPrimitives.ReadUInt16LittleEndian(payload.AsSpan(1)),
            BinaryPrimitives.ReadUInt16LittleEndian(payload.AsSpan(3)),
            BinaryPrimitives.ReadUInt16LittleEndian(payload.AsSpan(5)),
            BinaryPrimitives.ReadUInt16LittleEndian(payload.AsSpan(7)),
            payload[9],
            payload[10],
            payload[11]);
    }

    public static byte[] EncodeError(int code, string message)
    {
        using var stream = new MemoryStream();
        using var writer = new BinaryWriter(stream, Encoding.UTF8, leaveOpen: true);
        writer.Write(code);
        WriteString(writer, message);
        writer.Flush();
        return stream.ToArray();
    }

    private static void WriteString(BinaryWriter writer, string value)
    {
        var bytes = Encoding.UTF8.GetBytes(value ?? string.Empty);
        if (bytes.Length > ushort.MaxValue)
        {
            throw new ArgumentException("string too long", nameof(value));
        }
        writer.Write((ushort) bytes.Length);
        writer.Write(bytes);
    }

    private static string ReadString(BinaryReader reader)
    {
        var length = reader.ReadUInt16();
        var bytes = reader.ReadBytes(length);
        return Encoding.UTF8.GetString(bytes);
    }

    private static bool ReadExact(Stream stream, byte[] buffer, int offset, int count)
    {
        while (count > 0)
        {
            var read = stream.Read(buffer, offset, count);
            if (read <= 0)
            {
                return false;
            }
            offset += read;
            count -= read;
        }
        return true;
    }
}
