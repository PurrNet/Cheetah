// The packets one player's machine sends others' (PurrNet.Cheetah.Packets.cs), over a stand-in for the engine's half: what
// each field's type is as bytes and back, who hears what, and what is said where nothing is sent. The Godot addon has the
// same files (Analyzer/build.mjs). A packet is written twice, with the classes .NET makes as it runs and as a platform that
// makes none does (PacketCodecs.Boxes): one machine may be either.

using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet;
using PurrNet.Cheetah;

#pragma warning disable 649 // A type's fields are what is tested, set or not

static class PacketsTest
{
    enum Kind : byte { Shot, Shout = 200 }
    struct Item { public int id; public string name; public Kind kind; }
    struct Voice : IPacket { public ushort sequence; public byte[] data; }
    struct Ping : IPacket { }
    struct Everything : IPacket
    {
        public bool on; public sbyte i8; public byte u8; public short i16; public ushort u16; public char letter; public int i32; public uint u32;
        public long i64; public ulong u64; public float f32; public double f64; public string text, none; public byte[] raw; public int[] numbers;
        public Kind kind; public int? maybe, missing; public Item item; public List<Item> items; public HashSet<int> set; public Dictionary<string, int> map;
        public DateTime at; public TimeSpan took; public Guid guid; public PlayerID player; public List<PlayerID> players; public Kind[] kinds;
        [NonSerialized] public int kept;
        int hidden;
        public int Auto { get; set; }
        public Everything Hidden(int value) { hidden = value; return this; }
        public int Hidden() => hidden;
    }
    struct Bad : IPacket { public Item item; public Action done; }
    struct Deep : IPacket { public Node node; }
    struct Node { public List<Node> more; }
    struct Nothings : IPacket { public List<Ping> all; }
    static class AddOn { public struct Voice : IPacket { public ushort sequence; public byte[] data; } }

    // The engine's half: one game, whose packets come back as they were sent, from player 7
    sealed class Wire : IPacketCarrier
    {
        internal int run = 1;
        internal readonly Dictionary<string, uint> types = new Dictionary<string, uint>();
        internal readonly Queue<(uint sender, uint type, byte[] bytes)> came = new Queue<(uint, uint, byte[])>();
        internal readonly List<string> said = new List<string>();
        internal uint[] heard = Array.Empty<uint>(), to;
        internal byte[] sent;
        internal uint type;
        internal bool main = true;
        public int Run => run;
        public bool OnMain => main;
        public void Changed() { }
        public uint Type(string name, string shape, out string why)
        {
            why = null;
            if (!types.TryGetValue(name + "\0" + shape, out var number)) types[name + "\0" + shape] = number = (uint)types.Count + 1;
            return number;
        }
        public bool Hear(uint[] of, int count, out string why) { why = null; heard = of.Take(count).ToArray(); return true; }
        public bool Send(uint of, uint[] players, int count, byte[] bytes, int size)
        {
            (type, to, sent) = (of, players?.Take(count).ToArray(), bytes.Take(size).ToArray());
            return size <= Packets.MostBytes;
        }
        public int Next(byte[] bytes, out uint sender, out uint of)
        {
            sender = of = 0;
            if (!came.TryDequeue(out var next)) return -1;
            (sender, of) = (next.sender, next.type);
            next.bytes.CopyTo(bytes, 0);
            return next.bytes.Length;
        }
        public uint PlaceOf(PlayerID player) => (uint)player.id.value;
        public PlayerID PlayerAt(uint place) => place == 0 ? default : new PlayerID(place, false);
        public void Warn(string text) => said.Add("warning: " + text);
        public void Error(string text) => said.Add("error: " + text);
        public void Threw(Exception thrown, object target) => said.Add("threw: " + thrown.Message);
    }

    static PlayerID Player(uint number) => new PlayerID(number, false);

    internal static List<string> Problems()
    {
        var problems = new List<string>();
        void Is(string what, object got, object wanted) { if (!Equals(got, wanted)) problems.Add($"{what}: {got ?? "null"}, not {wanted ?? "null"}"); }
        void All(string what, object got, object wanted) => Is(what, string.Join(" ", ((System.Collections.IEnumerable)got).Cast<object>()), string.Join(" ", ((System.Collections.IEnumerable)wanted).Cast<object>()));
        string Fails(Action call) { try { call(); return null; } catch (Exception e) { return e.Message; } }

        var before = Packets.Carrier;
        var wire = new Wire();
        Packets.Carrier = wire;
        try
        {
            // Each type of field there and back, by both ways of writing it, to the same bytes
            var all = new Everything
            {
                on = true, i8 = -5, u8 = 250, i16 = -300, u16 = 60000, letter = 'é', i32 = int.MinValue, u32 = uint.MaxValue, i64 = long.MinValue, u64 = ulong.MaxValue,
                f32 = -1.5f, f64 = 1e300, text = "héllo ✓", raw = new byte[] { 0, 255, 3 }, numbers = new[] { 1, -2 }, kind = Kind.Shout, maybe = -7,
                item = new Item { id = 3, name = "axe" }, items = new List<Item> { new Item { name = "a", kind = Kind.Shout }, new Item() }, set = new HashSet<int> { 4, 5 },
                map = new Dictionary<string, int> { ["x"] = 1, ["y"] = 2 }, at = new DateTime(2026, 12, 30, 1, 2, 3, DateTimeKind.Utc), took = TimeSpan.FromSeconds(-3),
                guid = new Guid("00112233-4455-6677-8899-aabbccddeeff"), player = Player(9), players = new List<PlayerID> { Player(2), default }, kinds = new[] { Kind.Shout },
                kept = 12, Auto = 44,
            }.Hidden(8);
            string shape = null;
            byte[] same = null;
            foreach (var boxes in new[] { false, true })
            {
                PacketCodecs.Boxes = boxes;
                var codec = PacketCodecs.For<Everything>();
                var writer = new PacketWriter();
                codec.Write(writer, all);
                var bytes = writer.bytes.Take(writer.size).ToArray();
                Is("the same shape by both ways", codec.Shape, shape ??= codec.Shape);
                All("the same bytes by both ways", bytes, same ??= bytes);
                var reader = new PacketReader();
                reader.Start(bytes, bytes.Length);
                var got = codec.Read(reader);
                Is("all of it was read", reader.Whole, true);
                Is("numbers", (got.on, got.i8, got.u8, got.i16, got.u16, got.letter, got.i32), (all.on, all.i8, all.u8, all.i16, all.u16, all.letter, all.i32));
                Is("longer numbers", (got.u32, got.i64, got.u64, got.f32, got.f64), (all.u32, all.i64, all.u64, all.f32, all.f64));
                Is("text, and none", (got.text, got.none), (all.text, (string)null));
                All("bytes", got.raw, all.raw);
                All("an array", got.numbers, all.numbers);
                Is("an enum, and what may be none", (got.kind, got.maybe, got.missing), (all.kind, all.maybe, (int?)null));
                Is("a struct", (got.item.id, got.item.name, got.item.kind), (3, "axe", Kind.Shot));
                Is("a list of structs", (got.items.Count, got.items[0].name, got.items[0].kind, got.items[1].name), (2, "a", Kind.Shout, (string)null));
                Is("a set and a map", (got.set.SetEquals(all.set), got.map.Count, got.map["x"], got.map["y"]), (true, 2, 1, 2));
                Is("a date, a time and an id", (got.at, got.at.Kind, got.took, got.guid), (all.at, DateTimeKind.Utc, all.took, all.guid));
                Is("players", (got.player, got.players[0], got.players[1]), (Player(9), Player(2), default(PlayerID)));
                Is("a list of enums", got.kinds[0], Kind.Shout);
                Is("a private field, a property and one that isn't sent", (got.Hidden(), got.Auto, got.kept), (8, 44, 0));

                // Whatever else comes: nothing of it is believed, and nothing throws
                for (var cut = 0; cut < bytes.Length; cut++)
                {
                    reader.Start(bytes, cut);
                    codec.Read(reader);
                    if (reader.Whole) problems.Add($"a packet cut to {cut} of {bytes.Length} bytes was taken as whole");
                }
                var random = new Random(5);
                for (var i = 0; i < 3000; i++)
                {
                    var other = (byte[])bytes.Clone();
                    for (var k = random.Next(1, 6); k > 0; k--) other[random.Next(other.Length)] = (byte)random.Next(256);
                    reader.Start(other, other.Length);
                    var threw = Fails(() => codec.Read(reader));
                    if (threw != null) { problems.Add("changed bytes threw: " + threw); break; }
                }

                Is("what no packet holds, by its place", Fails(() => PacketCodecs.For<Bad>()),
                    "Bad.done is a Action, which a packet can't hold. Use numbers, bools, enums, text, players, entities, and arrays, lists and structs of those. A [NonSerialized] field isn't sent.");
                Is("one that never ends", Fails(() => PacketCodecs.For<Deep>())?.Contains("is nested more than 16 levels deep"), true);
                Is("a list of nothings", Fails(() => PacketCodecs.For<Nothings>())?.StartsWith("Nothings.all is a list of Ping, which has no fields"), true);
            }
            PacketCodecs.Boxes = false;
            Is("a voice chat's shape", PacketCodecs.For<Voice>().Shape, "{data:[u8],sequence:u16}");
            Is("the names of two add-ons' types", (PacketCodecs.NameOf(typeof(Voice)), PacketCodecs.NameOf(typeof(AddOn.Voice))), ("PacketsTest+Voice", "PacketsTest+AddOn+Voice"));
            Is("a name with types in it has no assembly", PacketCodecs.NameOf(typeof(List<Dictionary<int, string[]>>)),
                "System.Collections.Generic.List`1<System.Collections.Generic.Dictionary`2<System.Int32,System.String[]>>");

            // To everyone, to one, to some, and to nobody
            var frame = new Voice { sequence = 513, data = new byte[] { 9, 8 } };
            Is("sent to everyone", (Session.SendPacket(frame), wire.to), (true, (uint[])null));
            All("...in five bytes and a length", wire.sent, new byte[] { 3, 9, 8, 1, 2 });
            Is("sent to one", (Session.SendPacket(frame, Player(4)), string.Join(",", wire.to)), (true, "4"));
            Is("sent to some", (Session.SendPacket(frame, new List<PlayerID> { Player(4), Player(6) }), string.Join(",", wire.to)), (true, "4,6"));
            Is("sent to an array", (Session.SendPacket(frame, new[] { Player(3) }), string.Join(",", wire.to)), (true, "3"));
            Is("an empty list is nobody", (Session.SendPacket(frame, new List<PlayerID>()), wire.to?.Length), (true, (int?)0));
            Is("a type with no fields", (Session.SendPacket(new Ping()), wire.sent.Length), (true, 0));
            Is("nothing was said", string.Join("|", wire.said), "");
            wire.sent = null;
            Is("no player", (Session.SendPacket(frame, default(PlayerID)), wire.sent), (false, (byte[])null));
            Is("no list of players", Fails(() => Session.SendPacket(frame, (List<PlayerID>)null))?.StartsWith("Give the players to send it to."), true);
            Is("a number that isn't one", (Session.SendPacket(new Everything { f32 = float.NaN }), wire.sent), (false, (byte[])null));
            for (var i = 0; i < 3; i++) Session.SendPacket(new Everything { f64 = double.PositiveInfinity });
            All("each said once in a while", wire.said, new[]
            {
                "warning: Session.SendPacket: the player is nobody, so PacketsTest+Voice wasn't sent. Give one of Session.players, or leave the player out to send it to everyone else.",
                "warning: Session.SendPacket: PacketsTest+Everything has a number that is NaN or infinite, so it wasn't sent.",
            });
            wire.said.Clear();
            wire.main = false;
            Is("another thread", Fails(() => Session.SendPacket(frame)), "Session.SendPacket must be called on the main thread. Keep what another thread made, like a microphone's sound, and send it from the next frame.");
            wire.main = true;

            // Heard by its type, until it isn't, whatever a handler does
            var heard = new List<string>();
            void Hears(PlayerID sender, Voice voice) => heard.Add($"{sender.id.value}:{voice.sequence}:{voice.data.Length}");
            void Throws(PlayerID sender, Voice voice) => throw new InvalidOperationException("mine");
            void Comes(uint sender) { Session.SendPacket(frame); wire.came.Enqueue((sender, wire.type, wire.sent)); }
            Packets.Frame();
            Is("nothing is heard before anyone asks", wire.heard.Length, 0);
            Session.Subscribe<Voice>(Throws);
            Session.Subscribe<Voice>(Hears);
            Comes(7);
            Packets.Frame();
            Is("one type is heard", wire.heard.Length, 1);
            All("the next handler hears what the last threw at", heard, new[] { "7:513:2" });
            All("...which is said", wire.said, new[] { "threw: mine" });
            wire.said.Clear();
            Session.Unsubscribe<Voice>(Throws);
            Comes(0); // Nobody this machine knows
            wire.came.Enqueue((7, wire.type, new byte[] { 200, 1 })); // Not what a machine of this game writes
            wire.came.Enqueue((7, 4000, new byte[0]));
            Comes(8);
            Packets.Frame();
            All("only what is whole, of a player and of a type it hears", heard, new[] { "7:513:2", "8:513:2" });
            // Another game: its types have numbers of their own
            wire.run = 2;
            wire.types.Clear();
            wire.types["taken"] = 1;
            wire.heard = Array.Empty<uint>();
            Packets.Frame();
            Is("told again to the next game", string.Join(",", wire.heard), "2");
            // A handler that ends the game hears no more of it, and no game takes nothing
            void Ends(PlayerID sender, Voice voice) => wire.run = 0;
            Session.Subscribe<Voice>(Ends);
            Comes(1);
            Comes(2);
            Packets.Frame();
            Is("the one that ended it was the last", (heard.Count, wire.came.Count), (3, 1));
            wire.came.Clear();
            Is("with no match", (Session.SendPacket(frame), wire.said.Single()), (false,
                "warning: Session.SendPacket: this machine is in no match, so PacketsTest+Voice wasn't sent. Send it after Session.Connected."));
            wire.run = 3;
            Session.Unsubscribe<Voice>(Hears);
            Session.Unsubscribe<Voice>(Ends);
            Session.Unsubscribe<Voice>(Ends); // Already gone
            Packets.Frame();
            Is("heard no more", wire.heard.Length, 0);
            // Once it plays, a voice chat's packets make no garbage but their own bytes
            Session.Subscribe<Voice>(Hears);
            Packets.Forget();
            Packets.Frame();
            Is("the program stopped playing", wire.heard.Length, 0);
        }
        finally
        {
            Packets.Forget();
            Packets.Carrier = before;
            PacketCodecs.Boxes = false;
        }
        return problems;
    }
}
