// Unity's half of the packets one player's machine sends others' (Session.SendPacket, PurrNet.Cheetah.Packets.cs): the
// running game carries them (purr_embed_send_packet), players are who PurrNet says they are (PurrRunner.PlayerOf), and a
// field that names a simulated object goes as its entity.

using System;
using System.Threading;
using UnityEngine;
using UnityEngine.Scripting;

namespace PurrNet.Cheetah.Unity
{
    internal sealed class PurrPackets : IPacketCarrier
    {
        [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            mainThread = Thread.CurrentThread.ManagedThreadId; // Unity calls this on its main thread
            Packets.Carrier = new PurrPackets();
            PacketCodecs.Reference = Reference;
            PurrRunner.PacketsFrame = Packets.Frame;
            Application.quitting -= Packets.Forget; // Also as Play stops in the editor
            Application.quitting += Packets.Forget;
        }

        static int mainThread;

        static PacketCodec Reference(Type type)
        {
            if (typeof(ScriptableObject).IsAssignableFrom(type)) return (PacketCodec)Activator.CreateInstance(typeof(PurrPacketAsset<>).MakeGenericType(type));
            var by = PurrReferences.Codec(type);
            return by == null ? null : (PacketCodec)Activator.CreateInstance(typeof(PurrPacketReference<>).MakeGenericType(type), by);
        }

        int IPacketCarrier.Run => PurrRunner.current is { } runner ? runner.PacketsRun : 0;
        bool IPacketCarrier.OnMain => Thread.CurrentThread.ManagedThreadId == mainThread;

        void IPacketCarrier.Changed()
        {
        }

        uint IPacketCarrier.Type(string name, string shape, out string why)
        {
            var type = PurrRunner.current.PacketType(name, shape);
            why = type == 0 ? PurrRunner.current.Refused() : null;
            return type;
        }

        bool IPacketCarrier.Hear(uint[] types, int count, out string why)
        {
            var heard = PurrRunner.current.HearPackets(types, count);
            why = heard ? null : PurrRunner.current.Refused();
            return heard;
        }

        bool IPacketCarrier.Send(uint type, uint[] players, int count, byte[] bytes, int size) => PurrRunner.current.SendPacket(type, players, count, bytes, size);
        int IPacketCarrier.Next(byte[] bytes, out uint sender, out uint type) => PurrRunner.current.PacketNext(bytes, out sender, out type);
        uint IPacketCarrier.PlaceOf(PlayerID player) => PurrRunner.PlaceAt(player);
        PlayerID IPacketCarrier.PlayerAt(uint place) => PurrRunner.PlayerAt(place);
        void IPacketCarrier.Warn(string text) => global::UnityEngine.Debug.LogWarning("Purr: " + text);
        void IPacketCarrier.Error(string text) => global::UnityEngine.Debug.LogError("Purr: " + text);
        void IPacketCarrier.Threw(Exception thrown, object target) => global::UnityEngine.Debug.LogException(thrown, target as global::UnityEngine.Object);
    }

    // A field that names an object of the match: its entity's two numbers, 0 for null. Who hears it gets the object that
    // shows that entity there, null where none does
    internal sealed unsafe class PurrPacketReference<T> : PacketCodec<T> where T : class
    {
        readonly PurrReferenceCodec<T> by;

        [Preserve]
        public PurrPacketReference(PurrReferenceCodec<T> by)
        {
            this.by = by;
            Shape = "entity";
        }

        internal override void Write(PacketWriter w, T value)
        {
            var at = stackalloc ulong[2];
            at[0] = at[1] = 0;
            var named = value as global::UnityEngine.Object; // (An interface's field may hold a plain object)
            if (value != null && (ReferenceEquals(named, null) || named != null))
            {
                by.Write(value, (byte*)at, null, 0);
                if (at[0] == 0 && at[1] == 0) w.wrong ??= $"has {(named != null ? named.name : value.ToString())}, which isn't in the match";
            }
            w.Bits(at[0], 8);
            w.Bits(at[1], 8);
        }

        internal override T Read(PacketReader r)
        {
            var at = stackalloc ulong[2];
            at[0] = r.Bits(8);
            at[1] = r.Bits(8);
            return at[0] == 0 && at[1] == 0 ? null : by.Read((byte*)at, null, null, null);
        }
    }

    // One of the game's assets goes as the number the build gave it, which every machine of the match has
    internal sealed class PurrPacketAsset<T> : PacketCodec<T> where T : ScriptableObject
    {
        [Preserve]
        public PurrPacketAsset() => Shape = "asset";

        internal override void Write(PacketWriter w, T value)
        {
            var row = 0;
            if (value != null && (IdentityHost.Current is not { } host || !IdentityRows<T>.Number(host, value, out row))) w.wrong ??= $"has {value.name}, an asset the game wasn't built with";
            w.Count((uint)row);
        }

        internal override T Read(PacketReader r)
        {
            var row = r.Count();
            var assets = IdentityHost.Current is { } host ? IdentityRows<T>.Of(host) : null;
            return assets != null && row < (uint)assets.Length ? assets[row] : null;
        }
    }
}
