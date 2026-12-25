using System;
using System.Runtime.InteropServices;

namespace PurrNet.Cheetah.Unity
{
    // A text field of a view packet's value: its handle in the packet's STRINGS (0 for empty), in the first of the
    // 8 bytes the game's C has for one.
    [StructLayout(LayoutKind.Sequential)]
    public struct PurrText
    {
        public uint handle;
        uint unused;

        public bool Empty => handle == 0;

        // Its characters, as this frame's packet has them.
        public string Read(PurrPacket packet)
        {
            return packet != null ? packet.Text(handle) : string.Empty;
        }

        // ...or `had`, the string read the frame before, where the text is still that: no new string till it changes.
        public string Read(PurrPacket packet, string had)
        {
            return packet != null ? packet.Text(handle, had) : string.Empty;
        }

        public string Read()
        {
            return Read(PurrRunner.current != null ? PurrRunner.current.packet : null);
        }

        public override string ToString()
        {
            return Read();
        }
    }

    // A list field of a view packet's value: its elements, side by side, in the packet's STRINGS. Lists whose
    // elements hold text or lists aren't in the packet: they read as empty. Its handle is in the first of the 8 bytes
    // the game's C has for one.
    [StructLayout(LayoutKind.Sequential)]
    public struct PurrList
    {
        public uint handle;
        uint unused;

        public unsafe int Count<T>(PurrPacket packet = null) where T : unmanaged
        {
            packet = packet ?? PurrRunner.current?.packet;
            if (packet == null) return 0;
            packet.List(handle, (uint)sizeof(T), out var count);
            return count;
        }

        // Its `i`th element, or zero past its end.
        public unsafe T Get<T>(int i, PurrPacket packet = null) where T : unmanaged
        {
            packet = packet ?? PurrRunner.current?.packet;
            if (packet == null) return default;
            var at = packet.List(handle, (uint)sizeof(T), out var count);
            return at != null && (uint)i < (uint)count ? ((T*)at)[i] : default;
        }

        public unsafe T[] ToArray<T>(PurrPacket packet = null) where T : unmanaged
        {
            packet = packet ?? PurrRunner.current?.packet;
            if (packet == null) return System.Array.Empty<T>();
            var at = (T*)packet.List(handle, (uint)sizeof(T), out var count);
            var items = new T[count];
            for (var i = 0; i < count; i++) items[i] = at[i];
            return items;
        }
    }

    // A map or set field of a view packet's value: its handle in the packet's STRINGS (0 for empty), in the first of the
    // 32 bytes the game's C has for one (PurrRead.Map and Set read it).
    [StructLayout(LayoutKind.Explicit, Size = 32)]
    public struct PurrMap
    {
        [FieldOffset(0)] public uint handle;
    }

    // A grid field of a view packet's value: its handle in the packet's STRINGS (PurrRead.Grid2 and Grid3 read it), in
    // the first of the 8 bytes the game's C has for one.
    [StructLayout(LayoutKind.Sequential)]
    public struct PurrGrid
    {
        public uint handle;
        uint unused;
    }

    // An entity field: Purr's handle of one, which the packet's entities have too (PurrEntityRow).
    [StructLayout(LayoutKind.Sequential)]
    public struct PurrEntityId : IEquatable<PurrEntityId>
    {
        public ulong birth;
        public ulong lineage;
        public bool IsNull => birth == 0 && lineage == 0;
        public bool Equals(PurrEntityId other) => birth == other.birth && lineage == other.lineage;
        public override bool Equals(object value) => value is PurrEntityId other && Equals(other);
        public override int GetHashCode() => unchecked(birth.GetHashCode() * 397 ^ lineage.GetHashCode());
        public static bool operator ==(PurrEntityId a, PurrEntityId b) => a.Equals(b);
        public static bool operator !=(PurrEntityId a, PurrEntityId b) => !a.Equals(b);
        public override string ToString() => IsNull ? "none" : $"Entity({birth:x16}:{lineage:x16})";
        public static implicit operator PurrEntityId(PurrEntityRow row) => row.id;
    }

    // One of this machine's local entities: the local world's handle, laid out as PurrEntityId (a LocalEntity field of a
    // value). Its handles are a namespace of their own, the same two words may be a match entity's too, so it's a type
    // of its own: a lookup (PurrRunner.GameObjectOf) or a command never takes one for the other.
    [StructLayout(LayoutKind.Sequential)]
    public struct PurrLocalEntityId : IEquatable<PurrLocalEntityId>
    {
        public ulong birth;
        public ulong lineage;
        public bool IsNull => birth == 0 && lineage == 0;
        public bool Equals(PurrLocalEntityId other) => birth == other.birth && lineage == other.lineage;
        public override bool Equals(object value) => value is PurrLocalEntityId other && Equals(other);
        public override int GetHashCode() => unchecked(birth.GetHashCode() * 397 ^ lineage.GetHashCode());
        public static bool operator ==(PurrLocalEntityId a, PurrLocalEntityId b) => a.Equals(b);
        public static bool operator !=(PurrLocalEntityId a, PurrLocalEntityId b) => !a.Equals(b);
        public override string ToString() => IsNull ? "none" : $"LocalEntity({birth:x16}:{lineage:x16})";
    }
}
