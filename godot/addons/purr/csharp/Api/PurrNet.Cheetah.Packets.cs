// Shared by the Unity package and the Godot addon (compiler/csharp/Analyzer/build.mjs).
// Packets: what one player's machine tells others' outside the match (Session.SendPacket, Session.Subscribe). A struct's
// full name and its fields make its type (purr_embed_packet_type), so two add-ons' never meet, and neither do two versions
// of one. Who carries them is the engine's runner (IPacketCarrier); PurrNet.Cheetah.Packets.Fields.cs makes them bytes.

using System;
using System.Collections.Generic;

namespace PurrNet.Cheetah
{
    /// <summary>
    /// A struct players' machines send each other outside the match, like a voice chat's sound or a cursor. Send one with
    /// <c>Session.SendPacket</c> and hear one with <c>Session.Subscribe</c>.
    /// <para>Packets aren't part of the match: one can be lost, arrive twice or arrive late, and nothing resends it. Use a
    /// command for anything the match must know. A packet holds up to 512 bytes: numbers, text, players, entities, lists,
    /// arrays, and structs of those.</para>
    /// <code>public struct VoiceFrame : IPacket { public ushort sequence; public byte[] data; }</code>
    /// </summary>
    public interface IPacket { }

    // What carries packets between the machines of a match: the engine's runner, over purr/embed.h's calls
    internal interface IPacketCarrier
    {
        // Another number for each game the program runs, 0 while none runs
        int Run { get; }
        bool OnMain { get; } // Whether this is the thread the game's frames run on
        // The types this machine hears are others now: Packets.Frame says which
        void Changed();
        // The number of the type called `name` with the fields `shape`: 0 where it can't have one, and `why`
        uint Type(string name, string shape, out string why);
        // The types this machine hears from now on: false where it can't, and `why`
        bool Hear(uint[] types, int count, out string why);
        // To the `count` places of `players`, or to everyone else with null. False where it wasn't sent, and the engine's
        // log says why
        bool Send(uint type, uint[] players, int count, byte[] bytes, int size);
        // The next one that came into `bytes`: how many it is, -1 for none
        int Next(byte[] bytes, out uint sender, out uint type);
        // A player's place in the match, 0 for none in it, and the player there, default for none
        uint PlaceOf(PlayerID player);
        PlayerID PlayerAt(uint place);
        void Warn(string text);
        void Error(string text);
        void Threw(Exception thrown, object target);
    }

    internal static class Packets
    {
        internal const int MostBytes = 512, MostTypes = 32; // PURR_PACKET_BYTES and PURR_PACKET_TYPES

#if GODOT
        internal static IPacketCarrier Carrier = new PurrGodotPackets();
#else
        internal static IPacketCarrier Carrier; // The engine's, from when the program starts playing
#endif
        static int Run => Carrier != null ? Carrier.Run : 0;

        static readonly List<PacketChannel> channels = new List<PacketChannel>(); // Of every type sent or heard so far
        static readonly Dictionary<uint, PacketChannel> heard = new Dictionary<uint, PacketChannel>();
        static readonly PacketWriter writer = new PacketWriter();
        static readonly PacketReader reader = new PacketReader();
        static readonly byte[] came = new byte[MostBytes];
        static uint[] places = new uint[16];
        static int changed = 1, told, toldRun; // Which types are heard, by when they changed

        internal static void Register(PacketChannel channel) => channels.Add(channel);

        internal static void Changed()
        {
            changed++;
            Carrier?.Changed();
        }

        internal static void Warn(string text)
        {
            if (Carrier != null) Carrier.Warn(text);
#if UNITY_5_3_OR_NEWER
            else global::UnityEngine.Debug.LogWarning("Purr: " + text); // An editor that isn't playing
#endif
        }

        // The game's handlers go as the program stops playing: an editor that keeps its domain keeps statics
        internal static void Forget()
        {
            foreach (var channel in channels) channel.Forget();
            Changed();
        }

        static void OnMain(string member)
        {
            if (Carrier != null && !Carrier.OnMain)
                throw new InvalidOperationException($"{member} must be called on the main thread. Keep what another thread made, like a microphone's sound, and send it from the next frame.");
        }

        internal static void Subscribe<T>(Action<PlayerID, T> handler) where T : struct, IPacket
        {
            if (handler == null) throw new ArgumentNullException(nameof(handler));
            OnMain("Session.Subscribe");
            PacketChannel<T>.Instance.Add(handler);
        }

        internal static void Unsubscribe<T>(Action<PlayerID, T> handler) where T : struct, IPacket
        {
            OnMain("Session.Unsubscribe");
            if (handler != null) PacketChannel<T>.Instance.Remove(handler);
        }

        static uint Place(PlayerID player) => Carrier != null ? Carrier.PlaceOf(player) : 0;

        internal static bool SendAll<T>(T packet) where T : struct, IPacket => Send(packet, null, 0);

        internal static bool SendTo<T>(T packet, PlayerID player) where T : struct, IPacket
        {
            OnMain("Session.SendPacket");
            var channel = PacketChannel<T>.Instance;
            if (player == default)
            {
                channel.Refused(PacketRefusal.Nobody, $"Session.SendPacket: the player is nobody, so {channel.Name} wasn't sent. Give one of Session.{PlayersName}, or leave the player out to send it to everyone else.");
                return false;
            }
            places[0] = Place(player);
            return Send(packet, places, 1);
        }

        internal static bool SendTo<T>(T packet, IReadOnlyList<PlayerID> players) where T : struct, IPacket
        {
            if (players == null) throw new ArgumentNullException(nameof(players), "Give the players to send it to. To send it to everyone else, call Session.SendPacket(packet).");
            OnMain("Session.SendPacket");
            var count = players.Count;
            if (places.Length < count) places = new uint[Math.Max(count, places.Length * 2)];
            // One who left the match has no place: 0, which is nobody
            for (var i = 0; i < count; i++) places[i] = Place(players[i]);
            return Send(packet, places, count);
        }

#if GODOT
        const string PlayersName = "Players", ConnectedName = "Session.Connected";
#else
        const string PlayersName = "players", ConnectedName = "Session.Connected";
#endif

        static bool Send<T>(T packet, uint[] to, int count) where T : struct, IPacket
        {
            OnMain("Session.SendPacket");
            var channel = PacketChannel<T>.Instance;
            var run = Run;
            if (run == 0)
            {
                channel.Refused(PacketRefusal.NoMatch, $"Session.SendPacket: this machine is in no match, so {channel.Name} wasn't sent. Send it after {ConnectedName}.");
                return false;
            }
            if (!Named(channel, run)) return false;
            writer.Clear();
            channel.Codec.Write(writer, packet);
            if (writer.wrong != null)
            {
                channel.Refused(PacketRefusal.Value, $"Session.SendPacket: {channel.Name} {writer.wrong}, so it wasn't sent.");
                return false;
            }
            return Carrier.Send(channel.type, to, count, writer.bytes, writer.size);
        }

        // Whether the running game has a number for the type
        static bool Named(PacketChannel channel, int run)
        {
            if (channel.run == run) return channel.type != 0;
            channel.run = run;
            channel.type = Carrier.Type(channel.Name, channel.Shape, out var why);
            if (channel.type == 0) Carrier.Error($"Packets of the type {channel.Name} can't be sent or heard: {why}");
            return channel.type != 0;
        }

        static void Tell(int run)
        {
            told = changed;
            toldRun = run;
            heard.Clear();
            var types = new uint[MostTypes];
            var count = 0;
            foreach (var channel in channels)
            {
                if (!channel.Heard || !Named(channel, run)) continue;
                if (count == MostTypes)
                {
                    Carrier.Error($"This machine hears {MostTypes} types of packets at most, so it doesn't hear {channel.Name}. Unsubscribe from another first, or make several one type with a field that says which it is.");
                    continue;
                }
                types[count++] = channel.type;
                heard[channel.type] = channel;
            }
            if (!Carrier.Hear(types, count, out var why)) Carrier.Error($"This machine hears no packets: {why}");
        }

        // Once a frame, after what became of the session was told: hands each packet that came to who hears it. A handler
        // may subscribe, send, or end the game
        internal static void Frame()
        {
            var run = Run;
            if (run == 0) return;
            if (told != changed || toldRun != run) Tell(run);
            while (heard.Count > 0 && Run == run)
            {
                var size = Carrier.Next(came, out var place, out var type);
                if (size < 0) return;
                if (!heard.TryGetValue(type, out var channel)) continue;
                var sender = Carrier.PlayerAt(place);
                if (sender == default) continue; // Their id isn't known here yet
                reader.Start(came, size);
                channel.Hear(sender, reader);
            }
        }
    }

    internal enum PacketRefusal { NoMatch, Nobody, Value, Count }

    // One type of packet: its name, its fields, who hears it
    internal abstract class PacketChannel
    {
        internal readonly string Name;
        internal uint type;
        internal int run; // The game `type` is of
        readonly DateTime[] said = new DateTime[(int)PacketRefusal.Count];

        protected PacketChannel(string name) => Name = name;

        internal abstract string Shape { get; }
        internal abstract bool Heard { get; }
        internal abstract void Hear(PlayerID sender, PacketReader reader);
        internal abstract void Forget();

        // As the embed says its own (packet_refused): once in a while, as code that sends each frame would fill the log
        internal void Refused(PacketRefusal why, string text)
        {
            var now = DateTime.UtcNow;
            if (now - said[(int)why] < TimeSpan.FromSeconds(5) && now >= said[(int)why]) return;
            said[(int)why] = now;
            Packets.Warn(text);
        }
    }

    internal sealed class PacketChannel<T> : PacketChannel where T : struct, IPacket
    {
        static PacketChannel<T> instance;
        internal static PacketChannel<T> Instance => instance ??= Make();

        internal readonly PacketCodec<T> Codec;
        Action<PlayerID, T>[] handlers = Array.Empty<Action<PlayerID, T>>();

        PacketChannel(PacketCodec<T> codec) : base(PacketCodecs.NameOf(typeof(T))) => Codec = codec;

        static PacketChannel<T> Make()
        {
            var made = new PacketChannel<T>(PacketCodecs.For<T>());
            Packets.Register(made);
            return made;
        }

        internal override string Shape => Codec.Shape;
        internal override bool Heard => handlers.Length > 0;

        internal void Add(Action<PlayerID, T> handler)
        {
            var next = new Action<PlayerID, T>[handlers.Length + 1];
            Array.Copy(handlers, next, handlers.Length);
            next[handlers.Length] = handler;
            handlers = next; // Another array, so one being gone through stays as it was
            if (next.Length == 1) Packets.Changed();
        }

        internal void Remove(Action<PlayerID, T> handler)
        {
            var at = Array.LastIndexOf(handlers, handler);
            if (at < 0) return;
            var next = new Action<PlayerID, T>[handlers.Length - 1];
            Array.Copy(handlers, next, at);
            Array.Copy(handlers, at + 1, next, at, next.Length - at);
            handlers = next;
            if (next.Length == 0) Packets.Changed();
        }

        internal override void Forget() => handlers = Array.Empty<Action<PlayerID, T>>();

        internal override void Hear(PlayerID sender, PacketReader reader)
        {
            var packet = Codec.Read(reader);
            if (!reader.Whole) return; // Only a changed game sends one that isn't
            foreach (var handler in handlers)
            {
                try
                {
                    handler(sender, packet);
                }
                catch (Exception e)
                {
                    Packets.Carrier?.Threw(e, handler.Target);
                }
            }
        }
    }
}
