// Match places use the same public PlayerID with or without the optional transport.
// With PurrNet installed, its assembly alone supplies these types. The CLI shares this file.
#if !PURR_HAS_PLAYER_ID
using System;
using System.Runtime.InteropServices;

namespace PurrNet.Packing
{
    [Serializable]
    public struct PackedULong : IEquatable<PackedULong>
    {
        public ulong value;

        public PackedULong(ulong value) => this.value = value;

        public static implicit operator PackedULong(ulong value) => new PackedULong(value);
        public static implicit operator ulong(PackedULong value) => value.value;
        public bool Equals(PackedULong other) => value == other.value;
        public override bool Equals(object obj) => obj is PackedULong other && Equals(other);
        public override int GetHashCode() => value.GetHashCode();
        public override string ToString() => value.ToString();
    }
}

namespace PurrNet
{
    [Serializable]
    [StructLayout(LayoutKind.Sequential, Pack = 1)]
    public readonly struct PlayerID : IEquatable<PlayerID>
    {
        public static PlayerID? GetDefaultNullable() => null;
        public static PlayerID? GetNullable(PlayerID player) => player;

        readonly Packing.PackedULong _id;

        public bool isBot { get; }
        public Packing.PackedULong id => _id;
        public static readonly PlayerID Server = new PlayerID(0, false);
        public bool isServer => _id == 0;

        public PlayerID(Packing.PackedULong id, bool isBot)
        {
            _id = id;
            this.isBot = isBot;
        }

        public override string ToString() => _id.value == 0 ? "Server" : _id.value.ToString("000");
        public override int GetHashCode() => (int)_id.value;
        public bool Equals(PlayerID other) => _id.value == other._id.value;
        public override bool Equals(object obj) => obj is PlayerID other && Equals(other);
        public static bool operator ==(PlayerID a, PlayerID b) => a._id.value == b._id.value;
        public static bool operator !=(PlayerID a, PlayerID b) => a._id.value != b._id.value;
    }
}
#endif
