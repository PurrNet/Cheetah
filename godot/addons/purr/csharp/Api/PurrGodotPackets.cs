// Godot's half of the packets one player's machine sends others' (Session.SendPacket, PurrNet.Cheetah.Packets.cs): the
// runner carries them with GDScript's (purr_packets.gd), and a field that is a node of the match goes as its entity.

using System;
using System.Collections.Generic;
using Godot;

namespace PurrNet.Cheetah
{
    internal sealed class PurrGodotPackets : IPacketCarrier
    {
        readonly Queue<(uint sender, uint type, byte[] bytes)> came = new Queue<(uint, uint, byte[])>();
        Node runner; // The one `packets` is of, and that gives each frame's once something was subscribed to
        GodotObject packets;
        bool hears;

        internal PurrGodotPackets() => PacketCodecs.Reference = type => typeof(Node).IsAssignableFrom(type) || type == typeof(ISimulatedNode) ? new PacketNode(type) : null;

        // The runner's purr_packets.gd, null with no runner
        GodotObject Its
        {
            get
            {
                var now = PurrGodotBridge.Runner();
                if (now == runner) return packets;
                runner = now;
                hears = false;
                return packets = now?.Get("_packets").AsGodotObject();
            }
        }

        int IPacketCarrier.Run => Its?.Call("run").AsInt32() ?? 0;
        bool IPacketCarrier.OnMain => OS.GetThreadCallerId() == OS.GetMainThreadId();

        void IPacketCarrier.Changed()
        {
            var its = Its;
            if (its == null) GD.PushError("Purr: Session.Subscribe can't hear anything, as " + PurrGodotBridge.NoRunner());
            else if (!hears) its.Call("csharp_hears_with", Callable.From<Godot.Collections.Array>(Frame));
            hears = its != null;
        }

        // The runner's, each frame: who sent each packet that came for C#, its type and its bytes, one after another
        void Frame(Godot.Collections.Array now)
        {
            for (var i = 0; i + 2 < now.Count; i += 3) came.Enqueue((now[i].AsUInt32(), now[i + 1].AsUInt32(), now[i + 2].AsByteArray()));
            Packets.Frame();
            came.Clear(); // The game ended as they were heard
        }

        uint IPacketCarrier.Type(string name, string shape, out string why)
        {
            var type = Its.Call("csharp_type", name, shape).AsUInt32();
            why = type == 0 ? packets.Call("refused").AsString() : null;
            return type;
        }

        bool IPacketCarrier.Hear(uint[] types, int count, out string why)
        {
            var heard = Its.Call("csharp_hears", Ints(types, count)).AsBool();
            why = heard ? null : packets.Call("refused").AsString();
            return heard;
        }

        bool IPacketCarrier.Send(uint type, uint[] players, int count, byte[] bytes, int size) =>
            Its.Call("csharp_send", type, players == null, Ints(players, count), bytes.AsSpan(0, size).ToArray()).AsBool();

        int IPacketCarrier.Next(byte[] bytes, out uint sender, out uint type)
        {
            sender = type = 0;
            if (!came.TryDequeue(out var next)) return -1;
            (sender, type) = (next.sender, next.type);
            next.bytes.CopyTo(bytes, 0);
            return next.bytes.Length;
        }

        static int[] Ints(uint[] of, int count)
        {
            var all = new int[count];
            if (count > 0) Buffer.BlockCopy(of, 0, all, 0, count * sizeof(uint));
            return all;
        }

        uint IPacketCarrier.PlaceOf(PlayerID player) => player.Id <= uint.MaxValue ? (uint)player.Id : 0;
        PlayerID IPacketCarrier.PlayerAt(uint place) => new PlayerID(place);
        void IPacketCarrier.Warn(string text) => GD.PushWarning("Purr: " + text);
        void IPacketCarrier.Error(string text) => GD.PushError("Purr: " + text);
        void IPacketCarrier.Threw(Exception thrown, object target) => GD.PushError(thrown.ToString());
    }

    // A node of the match: its entity's two numbers, 0 for null. Who hears it gets the node that shows that entity there,
    // null where none does or it's of another class
    internal sealed class PacketNode : PacketCodec
    {
        readonly Type type;

        internal PacketNode(Type type)
        {
            this.type = type;
            Shape = "entity";
        }

        internal override void WriteAny(PacketWriter w, object value)
        {
            var node = value as Node;
            var there = GodotObject.IsInstanceValid(node); // Not one that was freed
            var entity = there ? PurrGodotBridge.EntityShown(node) : default;
            if (value != null && entity == default) w.wrong ??= $"has {(there ? node.Name.ToString() : "a freed node")}, which isn't in the match";
            w.Bits(entity.birth, 8);
            w.Bits(entity.lineage, 8);
        }

        internal override object ReadAny(PacketReader r)
        {
            ulong birth = r.Bits(8), lineage = r.Bits(8);
            return birth == 0 && lineage == 0 ? null : PurrGodotBridge.NodeShowing(new Entity(birth, lineage), type);
        }
    }
}
