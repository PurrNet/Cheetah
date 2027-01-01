using System;
using System.IO;

// As a tool writes it: full of .NET, and the match names none of it, so none of it is the match's
public partial struct Toll
{
    public Toll(BinaryReader from)
    {
        paid = from.ReadInt32();
    }

    public byte[] Bytes => BitConverter.GetBytes(paid);

    public static Toll Read(BinaryReader from) => new Toll(from);

    public void Write(BinaryWriter to)
    {
        to.Write(Bytes);
        Written(Bytes.Length);
    }

    partial void Written(int bytes);
    partial void Written(int bytes) => Console.WriteLine(bytes);

    public static bool operator ==(Toll a, Toll b) => a.Bytes.AsSpan().SequenceEqual(b.Bytes);
    public static bool operator !=(Toll a, Toll b) => !(a == b);
    public override bool Equals(object other) => other is Toll toll && this == toll;
    public override int GetHashCode() => HashCode.Combine(paid);
}
