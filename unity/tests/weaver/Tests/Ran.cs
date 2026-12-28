// What the post-processor wrote, run: the woven assemblies are loaded, say their classes as Unity would have them
// say (their registration is called), and their fills, commands and questions run against a stand-in for the running
// game whose layouts are not C#'s own order, so nothing passes by having guessed where a field is.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Linq.Expressions;
using System.Reflection;
using System.Runtime.InteropServices;
using System.Runtime.Loader;
using Sim = PurrNet.Cheetah;

namespace WeaverTests
{
    // The woven assemblies are loaded from woven/, and everything they reference (the API, the stand-ins for Unity's)
    // is the tests' own, so the tests and the woven code speak of the same IdentityHost
    sealed class WovenContext : AssemblyLoadContext
    {
        readonly string folder;

        public WovenContext(string folder) : base("woven")
        {
            this.folder = folder;
        }

        protected override Assembly Load(AssemblyName name)
        {
            var path = Path.Combine(folder, name.Name + ".dll");
            return File.Exists(path) ? LoadFromAssemblyPath(path) : null;
        }
    }

    static unsafe class Ran
    {
        const BindingFlags Any = BindingFlags.Instance | BindingFlags.Static | BindingFlags.Public | BindingFlags.NonPublic;
        static readonly HashSet<(Type, string)> NoReads = new HashSet<(Type, string)>();
        static readonly HashSet<Type> NoTypes = new HashSet<Type>();

        static Assembly game, other;
        static Type Body, Launcher, Tag, Quiet, Sourced, Rules, Hud, Team, Mood, Watcher, Armor, Custom, Lamp, Bell, Tower, Blueprint, Seat, Sign, Kit;

        public static void Run()
        {
            var context = new WovenContext(Path.Combine(Program.Here, "woven"));
            game = context.LoadFromAssemblyPath(Path.Combine(Program.Here, "woven", "Weaver.Game.dll"));
            other = context.LoadFromAssemblyPath(Path.Combine(Program.Here, "woven", "Weaver.Other.dll"));
            Body = game.GetType("Fixture.Body", true);
            Launcher = game.GetType("Fixture.Launcher", true);
            Tag = game.GetType("Fixture.Tag", true);
            Quiet = game.GetType("Fixture.Quiet", true);
            Sourced = game.GetType("Fixture.Sourced", true);
            Lamp = game.GetType("Fixture.Lamp", true);
            Bell = game.GetType("Fixture.Bell", true);
            Tower = game.GetType("Fixture.Tower", true);
            Seat = game.GetType("Fixture.Seat", true);
            Kit = game.GetType("Fixture.Kit", true);
            Sign = game.GetType("Fixture.Sign", true);
            Blueprint = game.GetType("Fixture.Blueprint", true);
            Rules = game.GetType("Fixture.Rules", true);
            Team = game.GetType("Fixture.Team", true);
            Mood = game.GetType("Fixture.Mood", true);
            Watcher = game.GetType("Fixture.Watcher", true);
            Armor = game.GetType("Fixture.Armor", true);
            Custom = game.GetType("Fixture.Custom", true);
            Hud = other.GetType("Elsewhere.Hud", true);
            Program.Check(Hud.GetField("body").FieldType == Body, "the other assembly's classes are the woven game's");

            Program.Part("the registration, run", Registered);
            using var host = new Host();
            Schema(host);
            Program.Part("the fills, run", () => Filled(host));
            Program.Part("a game built otherwise than the scripts", () => Refused(host));
            Program.Part("the writes of [Local] fields, run", () => Wrote(host));
            Program.Part("the commands, run", () => Commanded(host));
            Program.Part("the questions, run", () => Asked(host));
            Program.Part("the game's ScriptableObject assets, run", () => Assets(host));
            Program.Part("the match's players, run", () => Players(host));
            Program.Part("the match's characters, run", () => Letters(host));
            Program.Part("the match's modules, run", () => Modules(host));
            Program.Part("a class added to an awake object", Added);
            Sim.IdentityHost.Current = null;
        }

        // ---- Help ----

        static object New(Type type) => Activator.CreateInstance(type);

        static object Got(object from, string field) => from.GetType().GetField(field, Any).GetValue(from);

        static void Put(object into, string field, object value) => into.GetType().GetField(field, Any).SetValue(into, value);

        static object Invoke(object on, string method, params object[] with) => on.GetType().GetMethod(method, Any).Invoke(on, with);

        // A field of a struct a field holds: custom.a
        static object Inner(object from, string field, string inner)
        {
            var held = Got(from, field);
            return held.GetType().GetField(inner, Any).GetValue(held);
        }

        // A call of `method` with `with`, compiled: what calling it costs is the method's own, with nothing of
        // reflection's. A parameter passed by reference (`in World`, `ref Board`) is handed a variable of its type.
        static Action Call(object on, MethodInfo method, params object[] with)
        {
            var parameters = method.GetParameters();
            var variables = new List<ParameterExpression>();
            var arguments = new Expression[parameters.Length];
            for (var i = 0; i < parameters.Length; i++)
            {
                var type = parameters[i].ParameterType;
                if (type.IsByRef)
                {
                    var variable = Expression.Variable(type.GetElementType());
                    variables.Add(variable);
                    arguments[i] = variable;
                }
                else arguments[i] = with[i] == null && type.IsValueType ? Expression.Default(type) : Expression.Constant(with[i], type);
            }
            var call = Expression.Call(on == null ? null : Expression.Constant(on), method, arguments);
            return Expression.Lambda<Action>(Expression.Block(variables, call)).Compile();
        }

        static Action Call(object on, string method, params object[] with) => Call(on, on.GetType().GetMethod(method, Any), with);

        static long Allocated(Action call, int times)
        {
            for (var i = 0; i < 16; i++) call();
            var before = GC.GetAllocatedBytesForCurrentThread();
            for (var i = 0; i < times; i++) call();
            return GC.GetAllocatedBytesForCurrentThread() - before;
        }

        static void Register(Assembly assembly)
        {
            assembly.GetType("PurrNet.Cheetah.Woven.Identities", true).GetMethod("Register", Any).Invoke(null, null);
        }

        // The stand-in's game: every type the fixture has, each field somewhere C#'s order wouldn't put it, an enum
        // in a width that isn't C#'s, a struct's fields in another order than C#'s
        static void Schema(Host host)
        {
            host.Types.Clear();
            // A text is eight bytes, as the game's C has it (a purr_text): the packet's handle in the first four
            host.Types.Add(new Laid("Fixture.Body", "component", 244, "Fixture.Body.local")
                .With("owner", 0, 16, "entity").With("facing", 16, 16, "plain").With("big", 32, 8, "int").With("precise", 40, 8, "float")
                .With("velocity", 48, 12, "float").With("spin", 60, 12, "float").With("mass", 72, 4, "float").With("hits", 76, 4, "int")
                .With("Score", 80, 4, "int").With("mood", 84, 4, "enum").With("label", 88, 8, "text").With("unread", 96, 4, "float")
                .With("team", 100, 1, "enum").With("awake", 101, 1, "bool").With("history", 104, 8, "list", null, 4).With("custom", 112, 8, "struct", "Fixture.Custom")
                .With("partner", 120, 16, "entity").With("deep", 136, 56, "struct", "Fixture.Deep").With("teams", 192, 8, "list", null, 1)
                .With("partners", 200, 8, "list", null, 16).With("path", 208, 8, "list", null, 12).With("names", 216, 8, "list", null, 4)
                .With("customs", 224, 8, "list", "Fixture.Custom", 8).With("odd", 232, 12, "struct", "Fixture.Odd"));
            host.Types.Add(new Laid("Fixture.Body.local", "local", 80)
                .With("counted", 0, 4, "int").With("seen", 4, 4, "float").With("who", 8, 16, "entity").With("feeling", 24, 1, "enum").With("note", 32, 8, "text")
                .With("aimedAt", 40, 16, "entity").With("tuned", 56, 8, "struct", "Fixture.Custom").With("picked", 64, 8, "list", null, 4).With("glow", 72, 4, "int")
                .With("drawn", 76, 4, "float"));
            host.Types.Add(new Laid("Fixture.Custom", "struct", 8).With("b", 0, 4, "float").With("a", 4, 4, "int"));
            host.Types.Add(new Laid("Fixture.Deep", "struct", 56)
                .With("inner", 0, 8, "struct", "Fixture.Custom").With("weights", 8, 8, "list", null, 4).With("aim", 16, 16, "entity").With("at", 32, 12, "plain")
                .With("mood", 44, 4, "enum").With("title", 48, 8, "text"));
            host.Types.Add(new Laid("Fixture.Odd", "struct", 12).With("fine", 0, 4, "int").With("lookup", 4, 8, "map"));
            host.Types.Add(new Laid("Fixture.Armor", "component", 4).With("plates", 0, 4, "int"));
            host.Types.Add(new Laid("Fixture.Calm.Quiet", "component", 56).With("rate", 0, 4, "float").With("value", 4, 4, "int").With("dice", 8, 8, "struct")
                .With("nav", 16, 40, "struct", "Navigation.NavMesh"));
            // The API's NavMesh as the game has it: more fields than C#'s, in another order
            host.Types.Add(new Laid("Navigation.NavMesh", "struct", 40).With("built", 0, 1, "bool").With("costs", 4, 8, "list", null, 4).With("neighbors", 12, 4, "int")
                .With("areas", 16, 8, "list", null, 4).With("indices", 24, 8, "list", null, 4).With("vertices", 32, 8, "list", null, 12));
            host.Types.Add(new Laid("Fixture.Launcher", "component", 4).With("fired", 0, 4, "int"));
            host.Types.Add(new Laid("Fixture.Tag", "component", 1));
            host.Types.Add(new Laid("Fixture.Sourced", "component", 4).With("kept", 0, 4, "int"));
            host.Types.Add(new Laid("Fixture.Lamp", "component", 8).With("ceiling", 0, 4, "int").With("level", 4, 4, "int"));
            host.Types.Add(new Laid("Fixture.Bell", "component", 4).With("rung", 0, 4, "int"));
            host.Types.Add(new Laid("Fixture.Launcher_Fire", "command", 16).With("toward", 4, 12, "float"));
            host.Types.Add(new Laid("Fixture.Shots.Paint", "command", 56).With("self", 40, 16, "entity")
                .With("amount", 0, 8, "float").With("other", 8, 16, "entity").With("name", 24, 8, "text").With("mood", 32, 4, "enum").With("team", 36, 1, "enum").With("loud", 37, 1, "bool"));
            host.Types.Add(new Laid("Fixture.Launcher_Push", "command", 4).With("force", 0, 4, "float"));
            host.Types.Add(new Laid("Fixture.Launcher_Queue", "command", 8).With("orders", 0, 8, "list", null, 4));
            host.Types.Add(new Laid("Fixture.Launcher_QueueUnsupported", "command", 8).With("orders", 0, 8, "list", null, 8));
            host.Types.Add(new Laid("Fixture.Order", "struct", 8).With("quantity", 0, 4, "int").With("team", 4, 1, "enum"));
            host.Types.Add(new Laid("Fixture.Quote", "struct", 16).With("note", 0, 8, "text").With("prices", 8, 8, "list", null, 4));
            host.Types.Add(new Laid("Fixture.Launcher_OrderBatch", "command", 32)
                .With("quote", 0, 16, "struct", "Fixture.Quote").With("more", 16, 8, "list", "Fixture.Order", 8).With("first", 24, 8, "struct", "Fixture.Order"));
            host.Types.Add(new Laid("Fixture.Launcher_Take", "command", 24).With("count", 0, 4, "int").With("crate", 8, 16, "entity"));
            host.Types.Add(new Laid("Fixture.Rules_Restart", "command", 4).With("round", 0, 4, "int"));
            host.Types.Add(new Laid("Fixture.Rules_Kick", "command", 8).With("force", 0, 4, "float").With("by", 4, 1, "enum"));
            // A data type's value is its row's number, as wide as its rows need: a byte here, two bytes among the local fields
            host.Types.Add(new Laid("Fixture.Tower", "component", 24, "Fixture.Tower.local")
                .With("bought", 0, 4, "int").With("deal", 4, 8, "struct", "Fixture.Deal").With("owned", 12, 8, "list", null, 1).With("blueprint", 20, 1, "enum"));
            host.Types.Add(new Laid("Fixture.Tower.local", "local", 12).With("price", 0, 4, "int").With("hovered", 4, 2, "enum").With("Shine", 8, 4, "int"));
            host.Types.Add(new Laid("Fixture.Deal", "struct", 8).With("discount", 0, 4, "int").With("blueprint", 4, 1, "enum"));
            host.Types.Add(new Laid("Fixture.Tower_Buy", "command", 8).With("count", 0, 4, "int").With("chosen", 4, 1, "enum"));
            host.Components[Body] = "Fixture.Body";
            host.Components[Quiet] = "Fixture.Calm.Quiet";
            host.Components[Launcher] = "Fixture.Launcher";
            host.Components[Tag] = "Fixture.Tag";
            host.Components[Sourced] = "Fixture.Sourced";
            host.Components[Lamp] = "Fixture.Lamp";
            host.Components[Bell] = "Fixture.Bell";
            host.Components[Armor] = "Fixture.Armor";
            // A player is its place in the match, four bytes
            host.Types.Add(new Laid("Fixture.Seat", "component", 24, "Fixture.Seat.local")
                .With("given", 0, 4, "int").With("turn", 4, 8, "struct", "Fixture.Turn").With("waiting", 12, 8, "list", null, 4).With("player", 20, 4, "PlayerID"));
            host.Types.Add(new Laid("Fixture.Seat.local", "local", 8).With("watched", 0, 4, "PlayerID").With("seen", 4, 4, "int"));
            host.Types.Add(new Laid("Fixture.Turn", "struct", 8).With("round", 0, 4, "int").With("player", 4, 4, "PlayerID"));
            host.Types.Add(new Laid("Fixture.Seat_Give", "command", 8).With("count", 0, 4, "int").With("to", 4, 4, "PlayerID"));
            host.Components[Tower] = "Fixture.Tower";
            host.Components[Seat] = "Fixture.Seat";
            // A character is a code point, four bytes
            host.Types.Add(new Laid("Fixture.Sign", "component", 20, "Fixture.Sign.local")
                .With("last", 0, 8, "struct", "Fixture.Stroke").With("word", 8, 8, "list", null, 4).With("letter", 16, 4, "char"));
            host.Types.Add(new Laid("Fixture.Sign.local", "local", 16).With("shown", 0, 8, "text").With("cursor", 8, 4, "char"));
            host.Types.Add(new Laid("Fixture.Stroke", "struct", 8).With("at", 0, 4, "int").With("key", 4, 4, "char"));
            host.Types.Add(new Laid("Fixture.Sign_Press", "command", 16).With("then", 0, 8, "list", null, 4).With("key", 8, 4, "char"));
            host.Components[Sign] = "Fixture.Sign";
            // The game's fields where the match has them, wherever C# does: a Slot's number of its own size
            host.Types.Add(new Laid("Fixture.Kit_Leashed", "command", 16).With("to", 0, 16, "entity"));
            host.Types.Add(new Laid("Fixture.Kit", "component", 88)
                .With("near", 0, 16, "entity").With("leash", 16, 24, "struct", "Fixture.Leash").With("nose", 40, 16, "struct", "Fixture.Slot<float3>")
                .With("bone", 56, 8, "struct", "Fixture.Slot<int>").With("met", 64, 8, "list", null, 16).With("bones", 72, 8, "list", "Fixture.Slot<int>", 8));
            host.Types.Add(new Laid("Fixture.Leash", "struct", 24).With("last", 0, 16, "entity").With("pull", 16, 8, "struct", "Fixture.Slot<float>"));
            host.Types.Add(new Laid("Fixture.Slot<float3>", "struct", 16).With("sets", 0, 4, "int").With("value", 4, 12, "float"));
            host.Types.Add(new Laid("Fixture.Slot<int>", "struct", 8).With("sets", 0, 4, "int").With("value", 4, 4, "int"));
            host.Types.Add(new Laid("Fixture.Slot<float>", "struct", 8).With("sets", 0, 4, "int").With("value", 4, 4, "float"));
            host.Components[Kit] = "Fixture.Kit";
        }

        // ---- What is said as the assemblies load ----

        static void Registered()
        {
            Program.Same(Sim.IdentityWeave.All.Count, 0, "nothing is said before an assembly's registration runs");
            Register(game);
            Program.Set(Sim.IdentityWeave.All.Select(c => c.Type.Name), "Body Launcher Tag Puck Quiet Sourced Lamp Bell Tower Seat Sign Kit", "the game's classes, said");
            // Unity runs it again as Play starts with the statics of the last Play kept: said once all the same
            var version = Sim.IdentityWeave.Version;
            Register(game);
            Program.Same(Sim.IdentityWeave.All.Count, 12, "said again, the classes are the same ones");
            Program.Same(Sim.IdentityWeave.Version, version, "...and nothing has moved");
            Program.Set(Sim.IdentityWeave.Asked.Select(t => t.Name), "Body Launcher Tag SimulatedIdentity", "the classes the game's plain code asks for, or reads a reference to");
            Program.Same(Sim.IdentityWeave.ReadElsewhere.Count, 0, "the game reads no other assembly's class");
            Register(other);
            Program.Set(Sim.IdentityWeave.ReadElsewhere.Select(r => r.Item1.Name + "." + r.Item2), "Quiet.value Body.unread Body.Score Body.mass Body.partner Body.customs Body.names", "what the other assembly's plain code reads");
            Program.Check(Sim.IdentityWeave.Version != version, "which the runtime is told has moved");
            Register(other);
            Program.Same(Sim.IdentityWeave.ReadElsewhere.Count, 7, "said again, the same");

            var body = Sim.IdentityWeave.Classes[Body];
            Program.Same(body.Component, "Fixture.Body", "Body's component");
            Program.Same(body.Read, 34, "how many of Body's values its assembly's plain code reads");
            Program.Check(body.Plain, "Body has plain code of its own");
            // The read ones first: what the fill of them goes by. A struct of the game's own is each of its values,
            // by its path; of this machine's fields, the ones the simulation's own code writes.
            Program.Set(body.Fields.Take(body.Read), "mass velocity spin hits awake team mood label owner big precise facing Score history custom.a custom.b partner"
                                                     + " deep.inner.a deep.inner.b deep.mood deep.title deep.at deep.aim deep.weights teams partners path customs customs[].a customs[].b seen note picked drawn", "Body's values that are read");
            Program.Set(body.Fields.Skip(body.Read), "unread aimedAt", "...and the ones that could be");
            // A value's bytes in C# and its kind: 0 the same bytes, 1 an enum, 2 text, 4 a reference; 16 more for a
            // list of them (the bytes are each element's), 32 more for one of this machine's
            var laid = new Dictionary<string, string>
            {
                ["mass"] = "4/0", ["velocity"] = "12/0", ["spin"] = "12/0", ["hits"] = "4/0", ["awake"] = "1/0", ["team"] = "4/1", ["mood"] = "1/1", ["label"] = "0/2",
                ["owner"] = "16/0", ["big"] = "8/0", ["precise"] = "8/0", ["facing"] = "16/0", ["Score"] = "4/0", ["unread"] = "4/0",
                ["history"] = "4/16", ["custom.a"] = "4/0", ["custom.b"] = "4/0", ["partner"] = "16/4", ["deep.inner.a"] = "4/0", ["deep.inner.b"] = "4/0", ["deep.mood"] = "1/1",
                ["deep.title"] = "0/2", ["deep.at"] = "12/0", ["deep.aim"] = "16/4", ["deep.weights"] = "4/16", ["teams"] = "4/17", ["partners"] = "16/20", ["path"] = "12/16",
                ["customs"] = "0/23", ["customs[].a"] = "4/0", ["customs[].b"] = "4/0",
                ["seen"] = "4/32", ["note"] = "0/34", ["picked"] = "4/48", ["drawn"] = "4/32", ["aimedAt"] = "16/36",
            };
            for (var i = 0; i < body.Fields.Length; i++)
                Program.Same(body.Sizes[i] + "/" + body.Kinds[i], laid.TryGetValue(body.Fields[i], out var wanted) ? wanted : "?", $"Body.{body.Fields[i]}'s bytes and kind in C#");
            // What a write in plain C# sends: this machine's fields the simulation's own code reads, of values a
            // write can pass (not the list, not what only plain C# or only the simulation's code uses)
            Program.Same(string.Join(" ", body.Sent ?? new string[0]), "seen who feeling note aimedAt tuned.a tuned.b glow", "Body's [Local] values a write sends");
            Program.Same(string.Join(" ", (body.SentSizes ?? new int[0]).Zip(body.SentKinds ?? new int[0], (size, kind) => size + "/" + kind)), "4/32 16/32 1/33 0/34 16/36 4/32 4/32 4/32", "...their bytes and kinds");
            Program.Set(Sim.IdentityWeave.WrittenTypes.Select(t => t.Name), "Body Tower Seat Sign", "the classes plain code writes a [Local] field of");
            Program.Check(Sim.IdentityWeave.Classes[Launcher].Sent == null && Sim.IdentityWeave.Classes[Quiet].Sent == null, "a class with none the simulation reads sends none");

            var quiet = Sim.IdentityWeave.Classes[Quiet];
            Program.Same(quiet.Component, "Fixture.Calm.Quiet", "a component the facts name otherwise than the class");
            Program.Same(quiet.Read, 0, "Quiet's fields its own assembly reads");
            Program.Set(quiet.Fields, "value rate dice nav.vertices nav.indices nav.areas nav.costs nav.built", "Quiet's fields that could be");
            Program.Check(!quiet.Plain, "a class with only the simulation's code has no plain code");
            var tag = Sim.IdentityWeave.Classes[Tag];
            Program.Check(tag.Fields.Length == 0 && !tag.Plain, "a class with nothing in it");
            Program.Check(Sim.IdentityWeave.Classes[Launcher].Plain && Sim.IdentityWeave.Classes[Launcher].Read == 0, "a class with an Update and no field read");
            Program.Check(!Sim.IdentityWeave.Classes[Sourced].Plain && Sim.IdentityWeave.Classes[Sourced].Read == 1, "a class another script reads");
            // The generated part of a class's shown lines is plain code the runner calls, not the class's own (an
            // Update): the frame goes through the class for the field a kept line follows, and for nothing where
            // its lines are shown once and handed what they read
            var lamp = Sim.IdentityWeave.Classes[Lamp];
            Program.Check(!lamp.Plain && lamp.Read == 1 && lamp.Fields[0] == "level", "a class with a line kept true is gone through for the field it follows alone");
            var bell = Sim.IdentityWeave.Classes[Bell];
            Program.Check(!bell.Plain && bell.Read == 0, "a class whose lines are shown once and handed their values is not gone through at all");
            Program.Check(typeof(Sim.IShownOnce).IsAssignableFrom(Bell) && typeof(Sim.IShownKept).IsAssignableFrom(Lamp), "...and is still what the runner plays lines on");
        }

        // ---- The fills ----

        static void Filled(Host host)
        {
            Sim.IdentityHost.Current = host;
            var body = Sim.IdentityWeave.Classes[Body];
            body.Resolve(host, Sim.IdentityWeave.ReadElsewhere, Sim.IdentityWeave.Asked);
            Program.Same(body.Schema, host.Index("Fixture.Body"), "Body is found in the running game");
            Program.Same(body.Filling, 2, "another assembly reads more of Body than its own does");
            Program.Check(body.Watched, "a class whose fields are read is gone through each frame");

            var first = (Sim.SimulatedIdentity)New(Body);
            var second = (Sim.SimulatedIdentity)New(Body);
            body.Room(2);
            body.Shown[0] = first;
            body.Shown[1] = second;
            body.Count = 2;
            // More instances than the lists began with: both grow, and keep what they had
            var began = body.Shown.Length;
            body.Rows[1] = (IntPtr)77;
            body.Room(began + 1);
            Program.Check(body.Shown.Length > began && body.Rows.Length == body.Shown.Length && body.LocalRows.Length == body.Shown.Length, "a class's lists grow together");
            Program.Check(ReferenceEquals(body.Shown[0], first) && ReferenceEquals(body.Shown[1], second) && body.Rows[1] == (IntPtr)77, "...keeping the instances listed");
            body.Rows[1] = IntPtr.Zero;
            var laid = host.Named("Fixture.Body");
            var row = (byte*)Marshal.AllocHGlobal(laid.Size + 8);
            // The frame's lists: where the packet has their elements
            var lists = (byte*)Marshal.AllocHGlobal(256);
            // Two launchers on GameObjects showing entities, and the classes on each
            var cannon = (Sim.SimulatedIdentity)New(Launcher);
            var mortar = (Sim.SimulatedIdentity)New(Launcher);
            cannon.shown = new Sim.Entity(5, 6);
            mortar.shown = new Sim.Entity(7, 8);
            host.Shown[cannon.shown] = new[] { cannon };
            host.Shown[mortar.shown] = new[] { (Sim.SimulatedIdentity)New(Tag), mortar };
            try
            {
                new Span<byte>(row, laid.Size + 8).Fill(0xEE);
                new Span<byte>(lists, 256).Fill(0xDD);
                var deep = host.Named("Fixture.Deep");
                var custom = host.Named("Fixture.Custom");
                // history: three ints
                *(int*)(row + laid.At("history")) = 5;
                *(int*)lists = 7;
                *(int*)(lists + 4) = 8;
                *(int*)(lists + 8) = 9;
                host.Lists[5] = ((IntPtr)lists, 12);
                // custom, the game's own struct, its fields where the game has them
                *(float*)(row + laid.At("custom") + custom.At("b")) = 1.5f;
                *(int*)(row + laid.At("custom") + custom.At("a")) = 31;
                // partner: the cannon
                *(ulong*)(row + laid.At("partner")) = 5;
                *(ulong*)(row + laid.At("partner") + 8) = 6;
                // deep: a struct in a struct, an enum wider than C#'s, a text, a vector, a reference, a list
                var deepAt = row + laid.At("deep");
                *(float*)(deepAt + deep.At("inner") + custom.At("b")) = 2.5f;
                *(int*)(deepAt + deep.At("inner") + custom.At("a")) = 32;
                *(int*)(deepAt + deep.At("weights")) = 6;
                *(float*)(lists + 16) = 0.25f;
                *(float*)(lists + 20) = 0.5f;
                host.Lists[6] = ((IntPtr)(lists + 16), 8);
                *(ulong*)(deepAt + deep.At("aim")) = 7;
                *(ulong*)(deepAt + deep.At("aim") + 8) = 8;
                *(UnityEngine.Vector3*)(deepAt + deep.At("at")) = new UnityEngine.Vector3 { x = 10, y = 20, z = 30 };
                *(int*)(deepAt + deep.At("title")) = 4;
                host.Texts[4] = "deep down";
                *(int*)(deepAt + deep.At("mood")) = 1;
                // teams: enums the game has in a byte each, C# in four
                *(int*)(row + laid.At("teams")) = 7;
                lists[32] = 2;
                lists[33] = 0;
                lists[34] = 1;
                host.Lists[7] = ((IntPtr)(lists + 32), 3);
                // partners: the mortar, none, an entity nothing shows, the cannon
                *(int*)(row + laid.At("partners")) = 8;
                var partners = (ulong*)(lists + 40);
                partners[0] = 7; partners[1] = 8;
                partners[2] = 0; partners[3] = 0;
                partners[4] = 99; partners[5] = 98;
                partners[6] = 5; partners[7] = 6;
                host.Lists[8] = ((IntPtr)partners, 64);
                // path: two vectors
                *(int*)(row + laid.At("path")) = 9;
                *(UnityEngine.Vector3*)(lists + 112) = new UnityEngine.Vector3 { x = 1, y = 2, z = 3 };
                *(UnityEngine.Vector3*)(lists + 124) = new UnityEngine.Vector3 { x = 4, y = 5, z = 6 };
                host.Lists[9] = ((IntPtr)(lists + 112), 24);
                // customs: two of the game's own structs, laid out otherwise than C# (b first)
                *(int*)(row + laid.At("customs")) = 10;
                *(float*)(lists + 136) = 0.5f; *(int*)(lists + 140) = 1;
                *(float*)(lists + 144) = 1.5f; *(int*)(lists + 148) = 2;
                host.Lists[10] = ((IntPtr)(lists + 136), 16);
                *(ulong*)(row + laid.At("owner")) = 11;
                *(ulong*)(row + laid.At("owner") + 8) = 22;
                *(UnityEngine.Quaternion*)(row + laid.At("facing")) = new UnityEngine.Quaternion { x = 0.1f, y = 0.2f, z = 0.3f, w = 0.4f };
                *(long*)(row + laid.At("big")) = -5_000_000_000L;
                *(double*)(row + laid.At("precise")) = 6.25;
                // Unity's types are the lowering's stand-ins here, which have Unity's fields and none of its code (a
                // constructor of theirs stores nothing): a value is made, and compared, by its fields
                *(UnityEngine.Vector3*)(row + laid.At("velocity")) = new UnityEngine.Vector3 { x = 1, y = 2, z = 3 };
                *(UnityEngine.Vector3*)(row + laid.At("spin")) = new UnityEngine.Vector3 { x = 4, y = 5, z = 6 };
                *(float*)(row + laid.At("mass")) = 2.5f;
                *(int*)(row + laid.At("hits")) = 42;
                *(int*)(row + laid.At("Score")) = 77;
                *(int*)(row + laid.At("label")) = 3;
                *(int*)(row + laid.At("mood")) = 2;      // C# has it in one byte, the game in four
                *(float*)(row + laid.At("unread")) = 9.5f;
                *(row + laid.At("team")) = 1;             // C# has it in four bytes, the game in one
                *(row + laid.At("awake")) = 1;
                host.Texts[3] = "third";
                body.Rows[0] = (IntPtr)row;
                body.Rows[1] = IntPtr.Zero;               // Its entity hasn't the component this frame
                body.Fill();

                Program.Same((float)Got(first, "mass"), 2.5f, "a float");
                var velocity = (UnityEngine.Vector3)Got(first, "velocity");
                Program.Check(velocity.x == 1 && velocity.y == 2 && velocity.z == 3, "a Vector3");
                var spin = (Unity.Mathematics.float3)Got(first, "spin");
                Program.Check(spin.x == 4 && spin.y == 5 && spin.z == 6, "a float3");
                Program.Same((int)Got(first, "hits"), 42, "an int");
                Program.Same((bool)Got(first, "awake"), true, "a bool");
                Program.Same(Got(first, "team").ToString(), "Blue", "an enum the game has narrower than C#");
                Program.Same(Got(first, "mood").ToString(), "Asleep", "an enum the game has wider than C#");
                Program.Same((string)Got(first, "label"), "third", "a text");
                Program.Same((Sim.Entity)Got(first, "owner"), new Sim.Entity(11, 22), "an Entity");
                Program.Same((long)Got(first, "big"), -5_000_000_000L, "a long");
                Program.Same((double)Got(first, "precise"), 6.25, "a double");
                var facing = (UnityEngine.Quaternion)Got(first, "facing");
                Program.Check(facing.x == 0.1f && facing.y == 0.2f && facing.z == 0.3f && facing.w == 0.4f, "a Quaternion");
                Program.Same((int)Got(first, "<Score>k__BackingField"), 77, "a property's field");
                Program.Same((float)Got(first, "unread"), 9.5f, "a field only another assembly reads, stored since it is said");
                // A list is made where the object had none, and filled
                var history = (List<int>)Got(first, "history");
                Program.Same(history == null ? "(none)" : string.Join(" ", history), "7 8 9", "a list of ints");
                // A struct of the game's own, each field from where the game has it
                Program.Same(Inner(first, "custom", "a") + " " + Inner(first, "custom", "b"), "31 1.5", "a struct of the game's own");
                // A reference to another entity by its class: that class on the GameObject showing it
                Program.Check(ReferenceEquals(Got(first, "partner"), cannon), "a reference to another entity is the class on the object showing it");
                var deepHas = Got(first, "deep");
                Program.Same(Inner(deepHas, "inner", "a") + " " + Inner(deepHas, "inner", "b"), "32 2.5", "a struct in a struct");
                Program.Same(Got(deepHas, "mood").ToString() + " " + Got(deepHas, "title"), "Angry deep down", "an enum and a text in a struct");
                var at = (UnityEngine.Vector3)Got(deepHas, "at");
                Program.Check(at.x == 10 && at.y == 20 && at.z == 30, "a vector in a struct");
                Program.Check(ReferenceEquals(Got(deepHas, "aim"), mortar), "a reference in a struct, on an object with other classes beside it");
                Program.Same(string.Join(" ", (List<float>)Got(deepHas, "weights")), "0.25 0.5", "a list in a struct");
                Program.Same(string.Join(" ", ((System.Collections.IEnumerable)Got(first, "teams")).Cast<object>()), "Green Red Blue", "a list of enums the game has narrower than C#");
                var others = ((System.Collections.IEnumerable)Got(first, "partners")).Cast<object>().ToList();
                Program.Check(others.Count == 4 && ReferenceEquals(others[0], mortar) && others[1] == null && others[2] == null && ReferenceEquals(others[3], cannon),
                    "a list of references: each the class on its object, null for none and for an entity nothing shows");
                var path = ((System.Collections.IEnumerable)Got(first, "path")).Cast<UnityEngine.Vector3>().ToList();
                Program.Check(path.Count == 2 && path[0].y == 2 && path[1].z == 6, "a list of vectors");
                // What plain C# isn't shown is never written, whatever the row has there
                Program.Check(Got(first, "names") == null, "a list plain C# isn't shown is left alone");
                var customs = ((System.Collections.IEnumerable)Got(first, "customs")).Cast<object>().ToList();
                Program.Same(string.Join(" ", customs.Select(c => Got(c, "a") + "/" + Got(c, "b"))), "1/0.5 2/1.5", "a list of the game's own structs, each element's values from where the game has them (the trial's tower defense)");
                Program.Same(Inner(first, "odd", "fine"), (object)0, "...and a struct that holds what isn't shown");
                // With no local fields found for the instance this frame, what is this machine's is as it was
                Program.Same((float)Got(first, "seen"), 0f, "what is this machine's is left alone where the frame has none of it");
                Program.Check(Got(first, "picked") == null, "...its list too");
                Program.Same((float)Invoke(first, "Sum"), 2.5f + 1 + 9 + 30 + 1 + 0.75f + 3 + 2 + 7, "plain code reads every kind of value");

                // A list is filled where it is: the same List<T>, shorter or longer as the frame has it
                host.Lists[5] = ((IntPtr)lists, 4);
                body.Fill();
                Program.Check(ReferenceEquals(Got(first, "history"), history) && string.Join(" ", history) == "7", "a list that got shorter is the list it was, with what it has now");
                *(int*)(lists + 4) = 80;
                host.Lists[5] = ((IntPtr)lists, 12);
                body.Fill();
                Program.Check(ReferenceEquals(Got(first, "history"), history) && string.Join(" ", history) == "7 80 9", "...and longer again");
                *(int*)(row + laid.At("history")) = 0;
                body.Fill();
                Program.Check(ReferenceEquals(Got(first, "history"), history) && history.Count == 0, "an empty list is the list it was, empty");
                *(int*)(row + laid.At("history")) = 5;

                // A reference that names the same entity is the object it was, with nothing looked up
                body.Fill();
                var looked = host.Looked;
                *(ulong*)(deepAt + deep.At("aim")) = 5;
                *(ulong*)(deepAt + deep.At("aim") + 8) = 6;
                body.Fill();
                Program.Check(ReferenceEquals(Inner(first, "deep", "aim"), cannon), "a reference that names another entity now is that one's class");
                // (the entity nothing shows is asked of each frame: it may be shown by the next)
                Program.Same(host.Looked - looked, 2, "only a reference that changed is looked up, and one no object shows");
                cannon.lost = true;
                body.Fill();
                Program.Check(Got(first, "partner") == null && Inner(first, "deep", "aim") == null, "a reference to an entity that lost the component is null");
                cannon.lost = false;
                body.Fill();
                Program.Check(ReferenceEquals(Got(first, "partner"), cannon), "...until it has it again");
                *(ulong*)(row + laid.At("partner")) = 0;
                *(ulong*)(row + laid.At("partner") + 8) = 0;
                body.Fill();
                Program.Check(Got(first, "partner") == null, "a reference that names no entity is null");
                *(ulong*)(row + laid.At("partner")) = 5;
                *(ulong*)(row + laid.At("partner") + 8) = 6;

                // This machine's fields, from the row of the component's local fields: the ones the simulation's
                // own code writes and plain C# reads, and no other
                var local = host.Named("Fixture.Body.local");
                var localRow = stackalloc byte[local.Size];
                new Span<byte>(localRow, local.Size).Fill(0xCC);
                *(float*)(localRow + local.At("seen")) = 2.25f;
                *(float*)(localRow + local.At("drawn")) = 0.5f;
                *(int*)(localRow + local.At("note")) = 3;
                *(int*)(localRow + local.At("picked")) = 5;
                Put(first, "counted", 12);
                body.LocalRows[0] = (IntPtr)localRow;
                body.Fill();
                Program.Same((float)Got(first, "seen") + " " + (float)Got(first, "drawn") + " " + Got(first, "note"), "2.25 0.5 third", "this machine's fields the simulation's code writes are stored from its local fields");
                Program.Same(string.Join(" ", (List<int>)Got(first, "picked")), "7 80 9", "...a list of them too");
                Program.Check((int)Got(first, "counted") == 12 && (Sim.Entity)Got(first, "who") == default && Got(first, "feeling").ToString() == "Calm" && (int)Got(first, "glow") == 0 && Inner(first, "tuned", "a").Equals(0),
                    "what the simulation's code never writes is plain C#'s own, and never stored");
                Program.Check(Got(first, "aimedAt") == null, "...nor what no plain code reads");
                Program.Same((float)Got(second, "seen"), 0f, "an instance with no local fields this frame keeps what it had");
                body.LocalRows[0] = IntPtr.Zero;
                *(float*)(localRow + local.At("seen")) = 9f;
                body.Fill();
                Program.Same((float)Got(first, "seen"), 2.25f, "...as one whose write is still to be sent does");
                body.LocalRows[0] = (IntPtr)localRow;
                *(float*)(localRow + local.At("seen")) = 2.25f;
                body.Rows[0] = IntPtr.Zero;
                *(float*)(localRow + local.At("drawn")) = 0.75f;
                body.Fill();
                Program.Same((float)Got(first, "drawn"), 0.75f, "this machine's fields are stored whether or not the match's are");
                body.Rows[0] = (IntPtr)row;
                // An instance whose entity hasn't the component this frame keeps what it had
                Program.Same((float)Got(second, "mass"), 1f, "an instance with no row is not stored");
                Program.Same((float)Got(second, "unread"), 7f, "...in any field");

                // A text that says the same is the same string: nothing is made of it each frame
                var label = Got(first, "label");
                body.Fill();
                Program.Check(ReferenceEquals(Got(first, "label"), label), "a text that hasn't changed is the string it was");
                host.Texts[3] = "changed";
                body.Fill();
                Program.Same((string)Got(first, "label"), "changed", "a text that changed");

                // Plain code runs on what was stored
                Invoke(first, "Update");
                Program.Same((Sim.Entity)Got(first, "who"), new Sim.Entity(11, 22), "Update reads what the fill stored");
                Program.Check((float)Got(first, "seen") != 0f, "...in every field it reads");
                Invoke(first, "LateUpdate");

                // With no other assembly reading it, the fill is the class's own: `unread` is never written
                body.Resolve(host, NoReads, NoTypes);
                Program.Same(body.Filling, 1, "with no other assembly's reading, the class's own fill runs");
                Put(first, "unread", 7f);
                *(float*)(row + laid.At("mass")) = 3.5f;
                body.Fill();
                Program.Same((float)Got(first, "mass"), 3.5f, "the class's own fill stores what its plain code reads");
                Program.Same((float)Got(first, "unread"), 7f, "a field no plain code reads is never written");
                Program.Check(body.FillsLocal, "a class one of whose stored values is this machine's has its local fields found each frame");
                // Lists, references, text and structs among them, with one entity nothing shows
                Program.Same(Allocated(body.Fill, 1000), 0L, "a fill allocates nothing");

                // A list of plain values is offered to the runtime whole before any element is stored (history,
                // deep.weights, path and this machine's picked: the same bytes in C# and in the game). Not a list of
                // references, and not one whose elements the game has in another width (teams, a byte each).
                host.Whole = true;
                host.Offered = host.Alike = host.NoRoom = 0;
                *(int*)(lists + 4) = 81;
                var weights = (List<float>)Got(Got(first, "deep"), "weights");
                var walked = weights.GetEnumerator();
                Program.Check(walked.MoveNext(), "(a list being walked)");
                body.Fill();
                Program.Same(host.Offered + "/" + host.Alike + "/" + host.NoRoom, "4/2/0", "the lists offered whole, and the ones that held the frame's elements already");
                Program.Same(string.Join(" ", history), "7 81 9", "a list taken whole has the frame's elements");
                Program.Same(string.Join(" ", (List<int>)Got(first, "picked")), "7 81 9", "...this machine's too");
                Program.Same(string.Join(" ", ((System.Collections.IEnumerable)Got(first, "teams")).Cast<object>()), "Green Red Blue", "...and one of another width is stored element by element as before");
                Program.Check(ReferenceEquals(Got(first, "history"), history) && ReferenceEquals(Got(Got(first, "deep"), "weights"), weights), "each is the list it was");
                // One that holds the frame's elements already is not written: what walks it goes on
                Program.Check(walked.MoveNext() && walked.Current == 0.5f, "a list left as it is can still be walked");
                host.Offered = host.Alike = 0;
                body.Fill();
                Program.Same(host.Offered + "/" + host.Alike, "4/4", "nothing changed: every list is left as it is");
                // What plain code did to one is put right the next time the class is filled
                history[1] = -1;
                history.Add(5);
                body.Fill();
                Program.Same(string.Join(" ", history), "7 81 9", "a list plain code changed is the frame's again");
                // Shorter, empty, and longer than it has room for: the fill adds what the runtime had no room for
                host.Lists[5] = ((IntPtr)lists, 8);
                body.Fill();
                Program.Same(string.Join(" ", history), "7 81", "taken whole, shorter");
                *(int*)(row + laid.At("history")) = 0;
                body.Fill();
                Program.Same(history.Count, 0, "taken whole, empty");
                *(int*)(row + laid.At("history")) = 5;
                var room = history.Capacity;
                var longer = (int*)Marshal.AllocHGlobal((room + 3) * 4);
                for (var i = 0; i < room + 3; i++) longer[i] = 100 + i;
                host.Lists[5] = ((IntPtr)longer, (room + 3) * 4);
                host.NoRoom = 0;
                body.Fill();
                // (this machine's `picked` is the same list of the frame's, and had no more room)
                Program.Check(host.NoRoom == 2 && history.Count == room + 3 && history[0] == 100 && history[room + 2] == 102 + room && ReferenceEquals(Got(first, "history"), history),
                    "a list with no room for the frame's elements is filled by the fill itself, and grows as a List<T> does");
                host.NoRoom = host.Alike = 0;
                body.Fill();
                Program.Check(host.NoRoom == 0 && host.Alike == 4, "...and is taken whole from then on");
                longer[1] = 7;
                body.Fill();
                Program.Same(history[1], 7, "one element changed");
                Program.Same(Allocated(body.Fill, 1000), 0L, "a fill whose lists are taken whole allocates nothing");
                host.Lists[5] = ((IntPtr)lists, 12);
                body.Fill();
                Marshal.FreeHGlobal((IntPtr)longer);
                host.Whole = false;
                body.Fill();
                Program.Same(string.Join(" ", history), "7 81 9", "(and the fill's own loop still stores them where the runtime takes none)");
                // ...and another assembly's reading of a field of this machine's stores it too
                body.Resolve(host, new HashSet<(Type, string)> { (Body, "aimedAt") }, NoTypes);
                *(ulong*)(localRow + local.At("aimedAt")) = 7;
                *(ulong*)(localRow + local.At("aimedAt") + 8) = 8;
                body.Fill();
                Program.Check(body.Filling == 2 && ReferenceEquals(Got(first, "aimedAt"), mortar), "a field of this machine's that only another assembly reads is stored once it is said");
                body.Resolve(host, NoReads, NoTypes);
            }
            finally
            {
                Marshal.FreeHGlobal((IntPtr)row);
                Marshal.FreeHGlobal((IntPtr)lists);
                body.Rows[0] = body.LocalRows[0] = IntPtr.Zero;
            }

            // A class only another assembly reads: the fields that one reads and no other
            var quiet = Sim.IdentityWeave.Classes[Quiet];
            quiet.Resolve(host, Sim.IdentityWeave.ReadElsewhere, Sim.IdentityWeave.Asked);
            Program.Same(quiet.Filling, 2, "Quiet is filled for the other assembly");
            var one = (Sim.SimulatedIdentity)New(Quiet);
            quiet.Room(1);
            quiet.Shown[0] = one;
            quiet.Count = 1;
            var values = stackalloc byte[8];
            *(float*)values = 1.5f;
            *(int*)(values + 4) = 5;
            quiet.Rows[0] = (IntPtr)values;
            quiet.Fill();
            Program.Same((int)Got(one, "value"), 5, "the field the other assembly reads is stored");
            Program.Same((float)Got(one, "rate"), 0f, "...and the one nothing reads is not");
            // Builtins.Random, a struct of the API's the game has as a struct of its own of the same bytes: stored whole
            // (the trial's bomber, whose class's every field was refused for it)
            var diceRead = new HashSet<(Type, string)> { (Quiet, "dice"), (Quiet, "value"), (Quiet, "nav") };
            var said = host.Said.Count;
            quiet.Resolve(host, diceRead, Sim.IdentityWeave.Asked);
            Program.Check(quiet.Filling == 2 && host.Said.Count == said, "a Builtins.Random field is placed" + (host.Said.Count > said ? ": " + host.Said[said] : ""));
            var rolled = stackalloc byte[56];
            rolled[16] = 1; // nav.built
            *(int*)(rolled + 4) = 6;
            *(long*)(rolled + 8) = 0x1234_5678_9abc;
            quiet.Rows[0] = (IntPtr)rolled;
            quiet.Fill();
            var dice = Got(one, "dice");
            Program.Same((long)dice.GetType().GetField("state").GetValue(dice), 0x1234_5678_9abcL, "...and stored whole");
            Program.Same((int)Got(one, "value"), 6, "...beside the class's other fields");
            // The API's Navigation.NavMesh, each of its fields by its name (the trial's rts read nav.built false)
            var nav = Got(one, "nav");
            Program.Same((bool)Got(nav, "built"), true, "a field of the API's struct that holds lists, by its name in the game's");
            Program.Check(Got(nav, "indices") is List<int> none && none.Count == 0, "...and its lists, empty where the game's are");
            // A field the running game has otherwise fails alone: the class's other fields are still stored
            host.Named("Fixture.Calm.Quiet").Fields[2] = ("dice", 8, 4, "int");
            said = host.Said.Count;
            quiet.Resolve(host, diceRead, Sim.IdentityWeave.Asked);
            Program.Check(host.Said.Count == said + 1 && host.Said[said].Contains("Fixture.Quiet.dice") && host.Said[said].Contains("as the value it starts with") && host.Said[said].Contains("its other fields are the match's"),
                "a field the game has otherwise is said, alone: " + (host.Said.Count > said ? host.Said[said] : "(nothing said)"));
            *(int*)(rolled + 4) = 7;
            quiet.Fill();
            Program.Same((int)Got(one, "value"), 7, "...and the class's other fields are still stored");
            Program.Same((long)dice.GetType().GetField("state").GetValue(Got(one, "dice")), 0x1234_5678_9abcL, "...but not that one");
            host.Named("Fixture.Calm.Quiet").Fields[2] = ("dice", 8, 8, "struct");
            quiet.Rows[0] = (IntPtr)values;
            // ...and with nothing reading it, the class costs nothing: the runtime doesn't go through it
            quiet.Resolve(host, NoReads, NoTypes);
            Program.Check(quiet.Schema >= 0 && quiet.Filling == 0 && !quiet.Watched, "a class whose fields nothing reads is not gone through");
            var tag = Sim.IdentityWeave.Classes[Tag];
            tag.Resolve(host, NoReads, NoTypes);
            Program.Check(tag.Filling == 0 && !tag.Watched, "nor one with nothing in it");
            tag.Resolve(host, NoReads, Sim.IdentityWeave.Asked);
            Program.Check(tag.Watched, "...until plain code asks for it");
            var launcher = Sim.IdentityWeave.Classes[Launcher];
            launcher.Resolve(host, NoReads, NoTypes);
            Program.Check(launcher.Filling == 0 && launcher.Watched, "a class with plain code of its own is gone through, to stop it where its entity loses it");
        }

        // A running game that has a field otherwise than the scripts do (built before they changed): none of that
        // field's values is stored, so no row is read past its end or as something it isn't, it is said once, and the
        // class's other fields are still stored
        static void Refused(Host host)
        {
            var body = Sim.IdentityWeave.Classes[Body];
            void Refuses(string field, (string Name, int Offset, int Size, string Kind)? instead, string says)
            {
                Schema(host);
                var laid = host.Named("Fixture.Body");
                var at = laid.Fields.FindIndex(f => f.Name == field);
                if (instead == null) laid.Fields.RemoveAt(at);
                else laid.Fields[at] = instead.Value;
                var said = host.Said.Count;
                body.Resolve(host, NoReads, NoTypes);
                Alone(field, $"Body.{field} otherwise in the running game");
                Program.Same(host.Said.Count, said + 1, "...and it is said once");
                if (host.Said.Count == said + 1)
                    Program.Check(host.Said[said].Contains("Fixture.Body." + field) && host.Said[said].Contains(says) && host.Said[said].Contains("build it again"), $"...with why and what to do: {host.Said[said]}");
            }
            // None of the field's values is stored, the fill that tests each place runs, and the class's other fields
            // are still stored
            void Alone(string value, string what)
            {
                var top = value.Split('.')[0];
                var mine = Enumerable.Range(0, body.Fields.Length).Where(i => body.Fields[i].Split('.')[0] == top).ToList();
                Program.Check(mine.Count > 0 && mine.All(i => body.At[i] == -1), $"{what}: none of Body.{top} is stored");
                Program.Check(body.Filling == 2 && Enumerable.Range(0, body.Read).Any(i => !mine.Contains(i) && body.At[i] >= 0), $"{what}: Body's other fields are still stored (filling {body.Filling})");
            }
            Refuses("hits", ("hits", 76, 8, "int"), "is 4 bytes in C#");
            Refuses("label", ("label", 84, 4, "int"), "is text in C#");
            Refuses("team", ("team", 96, 4, "float"), "is an enum in C#");
            Refuses("velocity", ("velocity", 48, 16, "struct"), "is 12 bytes in C#");
            Refuses("mass", ("mass", 242, 4, "float"), "of 244)");
            Refuses("Score", null, "isn't a field of the running game's");
            // A list the game has as something else, or of elements of another size
            Refuses("history", ("history", 100, 4, "int"), "is a list in C#");
            Refuses("partner", ("partner", 116, 16, "plain"), "is a reference to another entity in C#");
            void RefusesAfter(string value, Action<Host> change, string says, int told = 1)
            {
                Schema(host);
                change(host);
                var said = host.Said.Count;
                body.Resolve(host, NoReads, NoTypes);
                Alone(value, $"Body.{value} otherwise in the running game");
                Program.Check(host.Said.Count == said + told && host.Said[said].Contains("Fixture.Body." + value) && host.Said[said].Contains(says) && host.Said[said].Contains("build it again"),
                    $"...and it is said once, with why and what to do: {(host.Said.Count > said ? host.Said[said] : "(nothing said)")}");
            }
            RefusesAfter("history", h => h.Named("Fixture.Body").Element["history"] = 8, "is a list of 4 bytes each in C#");
            RefusesAfter("teams", h => h.Named("Fixture.Body").Element["teams"] = 3, "is a list of an enum in C#");
            RefusesAfter("partners", h => h.Named("Fixture.Body").Element["partners"] = 8, "is a list of references in C#");
            // A struct of the game's own the game has as something else, or without one of its fields
            RefusesAfter("custom.a", h => h.Named("Fixture.Body").Of.Remove("custom"), "is a struct in C#");
            // ...which every field of that struct's type is: the list `customs` and the [Local] `tuned` are said apart
            RefusesAfter("custom.a", h => h.Named("Fixture.Custom").Fields.RemoveAll(f => f.Name == "a"), "has no `a` in the running game", 3);
            RefusesAfter("deep.inner.a", h => h.Named("Fixture.Deep").Fields.RemoveAll(f => f.Name == "inner"), "has no `inner` in the running game");
            // A struct's value past its component's end is never read
            RefusesAfter("deep.inner.a", h => h.Named("Fixture.Body").Fields[h.Named("Fixture.Body").Fields.FindIndex(f => f.Name == "deep")] = ("deep", 240, 56, "struct"), "of 244)");
            // A component with no local fields, where C# has some that are stored
            RefusesAfter("seen", h => h.Named("Fixture.Body").Local = null, "has no local fields");
            RefusesAfter("seen", h => h.Named("Fixture.Body.local").Fields.RemoveAll(f => f.Name == "seen"), "isn't a field of the running game's");

            // A field no plain code reads may be anything: it is never looked for
            Schema(host);
            host.Named("Fixture.Body").Fields.RemoveAll(f => f.Name == "unread");
            var before = host.Said.Count;
            body.Resolve(host, NoReads, NoTypes);
            Program.Check(body.Filling == 1 && host.Said.Count == before, "a field nothing reads is not looked for");

            // A class the running game hasn't at all
            Schema(host);
            host.Types.RemoveAll(t => t.Name == "Fixture.Body" || t.Name == "Fixture.Tag");
            before = host.Said.Count;
            body.Resolve(host, NoReads, NoTypes);
            Program.Check(body.Schema < 0 && !body.Watched, "a class the running game hasn't is not gone through");
            Program.Check(host.Said.Count == before + 1 && host.Said[before].Contains("has no component `Fixture.Body`"), "...and it is said");
            before = host.Said.Count;
            Sim.IdentityWeave.Classes[Tag].Resolve(host, NoReads, NoTypes);
            Program.Same(host.Said.Count, before, "...but for one nothing reads, runs or asks for");
            Schema(host);
            body.Resolve(host, NoReads, NoTypes);
        }

        // ---- The writes of [Local] fields ----

        // Plain C# writing a [Local] field the simulation's own code reads says so (IdentityWeave.Wrote), the object
        // waits to be sent, and the class's own method writes the fields that were written, and no other, where the
        // running game has them
        static void Wrote(Host host)
        {
            Schema(host);
            Sim.IdentityHost.Current = host;
            Sim.IdentityWeave.Forget();
            var body = Sim.IdentityWeave.Classes[Body];
            body.Resolve(host, NoReads, NoTypes, Sim.IdentityWeave.WrittenTypes);
            Program.Check(body.Written && body.Wanted, "a class whose [Local] fields plain code writes is found in the running game for it");
            var local = host.Named("Fixture.Body.local");
            var custom = host.Named("Fixture.Custom");
            Program.Same(string.Join(" ", body.SentAt), $"{local.At("seen")} {local.At("who")} {local.At("feeling") | 1 << 24} {local.At("note")} {local.At("aimedAt")} {local.At("tuned") + custom.At("a")} {local.At("tuned") + custom.At("b")} {local.At("glow")}",
                "where each value goes among the running game's local fields");

            var one = (Sim.SimulatedIdentity)New(Body);
            var cannon = (Sim.SimulatedIdentity)New(Launcher);
            cannon.shown = new Sim.Entity(5, 6);
            Program.Check(one.wrote == 0 && Sim.IdentityWeave.Pending.Count == 0, "an object nothing wrote waits for nothing");
            Invoke(one, "LateUpdate");
            Invoke(one, "Pick", new List<int> { 1 });
            Program.Check(one.wrote == 0 && Sim.IdentityWeave.Pending.Count == 0, "a write of a field the simulation never reads, or of one a write can't pass, says nothing");
            Invoke(one, "Aim", cannon, "why");
            // feeling, note, aimedAt, tuned, and glow through its property
            Program.Same(one.wrote, 1ul << 3 | 1ul << 4 | 1ul << 5 | 1ul << 6 | 1ul << 8, "the [Local] fields written, as the object has them said");
            Program.Check(Sim.IdentityWeave.Pending.Count == 1 && ReferenceEquals(Sim.IdentityWeave.Pending[0], one), "an object something wrote waits to be sent");
            Put(one, "owner", new Sim.Entity(3, 4));
            Put(one, "mass", 2f);
            Invoke(one, "Update");
            Program.Same(one.wrote, 1ul << 0 | 1ul << 1 | 1ul << 3 | 1ul << 4 | 1ul << 5 | 1ul << 6 | 1ul << 8, "...more of them, as more are written");
            Program.Same(Sim.IdentityWeave.Pending.Count, 1, "...waiting once");
            Program.Check((int)Inner(one, "tuned", "a") == 5 && (int)Got(one, "glow") == 5 && Got(one, "feeling").ToString() == "Angry" && ReferenceEquals(Got(one, "aimedAt"), cannon),
                "what was written is in the object as plain C# wrote it");

            var bytes = stackalloc byte[local.Size + 8];
            new Span<byte>(bytes, local.Size + 8).Fill(0xEE);
            host.LocalHeldCount = 0;
            body.Put(one, (IntPtr)bytes, one.wrote);
            Program.Same(*(float*)(bytes + local.At("seen")), (float)Got(one, "seen"), "a float is written where the game has it");
            Program.Check(*(ulong*)(bytes + local.At("who")) == 3 && *(ulong*)(bytes + local.At("who") + 8) == 4, "an Entity");
            Program.Same((int)bytes[local.At("feeling")], 1, "an enum, in the game's own width");
            var held = *(int*)(bytes + local.At("note"));
            Program.Same(held > 0 && held < host.LocalHeld.Length ? host.LocalHeld[held] : null, "why", "a text");
            Program.Check(*(ulong*)(bytes + local.At("aimedAt")) == 5 && *(ulong*)(bytes + local.At("aimedAt") + 8) == 6, "a reference, as the entity its object shows");
            Program.Check(*(int*)(bytes + local.At("tuned") + custom.At("a")) == 5 && *(float*)(bytes + local.At("tuned") + custom.At("b")) == 0f, "a struct of the game's own, each field where the game has it");
            Program.Same(*(int*)(bytes + local.At("glow")), 5, "a field behind a property");
            // What wasn't written, or isn't sent, is as the entity's local fields had it
            Program.Check(*(uint*)(bytes + local.At("counted")) == 0xEEEEEEEE && *(uint*)(bytes + local.At("picked")) == 0xEEEEEEEE && *(uint*)(bytes + local.At("drawn")) == 0xEEEEEEEE
                          && bytes[local.At("feeling") + 1] == 0xEE && *(uint*)(bytes + local.Size) == 0xEEEEEEEE, "nothing else is written");

            // One field written is one field sent
            new Span<byte>(bytes, local.Size + 8).Fill(0xEE);
            body.Put(one, (IntPtr)bytes, 1ul << 8);
            Program.Check(*(int*)(bytes + local.At("glow")) == 5 && *(uint*)(bytes + local.At("seen")) == 0xEEEEEEEE && *(uint*)(bytes + local.At("tuned")) == 0xEEEEEEEE && *(uint*)(bytes + local.At("note")) == 0xEEEEEEEE,
                "a field that wasn't written since is not written again");
            // A reference to nothing, and to an object that shows no entity
            Invoke(one, "Aim", null, null);
            new Span<byte>(bytes, local.Size + 8).Fill(0xEE);
            body.Put(one, (IntPtr)bytes, one.wrote);
            Program.Check(*(ulong*)(bytes + local.At("aimedAt")) == 0 && *(ulong*)(bytes + local.At("aimedAt") + 8) == 0 && bytes[local.At("feeling")] == 0, "a reference to nothing is no entity");
            Invoke(one, "Tune", Activator.CreateInstance(Custom));
            var tune = Call(one, "Tune", Activator.CreateInstance(Custom));
            Program.Same(Allocated(tune, 1000), 0L, "a write of a [Local] field allocates nothing");
            var put = (Action)(() => body.Put(one, (IntPtr)bytes, 1ul << 0 | 1ul << 1 | 1ul << 3 | 1ul << 5 | 1ul << 6 | 1ul << 8));
            Program.Same(Allocated(put, 1000), 0L, "...nor the writing of what was written into the simulation's fields");

            // Nothing waits once it is forgotten (Play starts, a game stops)
            Sim.IdentityWeave.Forget();
            Program.Check(one.wrote == 0 && Sim.IdentityWeave.Pending.Count == 0, "what waited is forgotten as a game stops");

            // Another assembly's plain code: its write of a field the simulation reads is said, and of one it
            // doesn't is not; the property is written by its setter
            var hud = New(Hud);
            Put(hud, "body", one);
            Invoke(hud, "Mark", 3f);
            Program.Same(one.wrote, 1ul << 0 | 1ul << 8, "another assembly's write of a [Local] field is said as the class's own is");
            Program.Check((float)Got(one, "seen") == 3f && (int)Got(one, "counted") == 9 && (int)Got(one, "glow") == 4, "...and written");
            Sim.IdentityWeave.Forget();

            // With no game running, a write is the object's own, and what waits doesn't grow without end
            Sim.IdentityHost.Current = null;
            for (var i = 0; i < 5000; i++) Invoke(New(Body), "Tune", Activator.CreateInstance(Custom));
            Program.Check(Sim.IdentityWeave.Pending.Count <= 4096, $"with no game to send them to, what waits is started over: {Sim.IdentityWeave.Pending.Count} wait");
            Sim.IdentityWeave.Forget();
            Sim.IdentityHost.Current = host;

            // A game built before the field was written: nothing of the class is sent, said once, and its reads go on
            Schema(host);
            host.Named("Fixture.Body.local").Fields.RemoveAll(f => f.Name == "glow");
            var said = host.Said.Count;
            body.Resolve(host, NoReads, NoTypes, Sim.IdentityWeave.WrittenTypes);
            Program.Check(!body.Written && body.SentAt.All(a => a == -1) && body.Filling == 1, "a [Local] field the running game hasn't: nothing of the class is sent, and its fields are still shown");
            Program.Check(host.Said.Count == said + 1 && host.Said[said].Contains("Fixture.Body.glow") && host.Said[said].Contains("doesn't reach the simulation") && host.Said[said].Contains("Build the game again"),
                "...which is said once, with what to do: " + (host.Said.Count > said ? host.Said[said] : "(nothing said)"));
            // ...and a class nothing writes is not looked for at all
            said = host.Said.Count;
            body.Resolve(host, NoReads, NoTypes);
            Program.Check(!body.Written && host.Said.Count == said, "a class whose [Local] fields no plain code writes is not looked for");
            Schema(host);
            body.Resolve(host, NoReads, NoTypes);
        }

        // ---- The commands ----

        static void Commanded(Host host)
        {
            Schema(host);
            host.Generation++;
            var launcher = (Sim.SimulatedIdentity)New(Launcher);
            launcher.name = "Cannon";
            var fire = Call(launcher, "Fire", new UnityEngine.Vector3 { x = 1, y = 2, z = 3 }, default(PurrNet.PlayerID));

            // With no game running, a command is nothing: it is said, and the method's own code never runs
            Sim.IdentityHost.Current = null;
            fire();
            Program.Same(host.Sent, 0, "no command is sent with no game running");
            Program.Same((int)Got(launcher, "fired"), 0, "...and the method's own code doesn't run in C#");
            Sim.IdentityHost.Current = host;

            // On an object that shows no entity: not sent, said once
            var said = host.Said.Count;
            fire();
            fire();
            Program.Same(host.Sent, 0, "no command is sent of an object that shows no entity");
            Program.Same(host.Said.Count, said + 1, "...which is said once");
            if (host.Said.Count > said)
            {
                Program.Check(host.Said[said].Contains("Launcher.Fire") && host.Said[said].Contains("Cannon") && host.Said[said].Contains("has no entity in the match"), "...with the method and the object: " + host.Said[said]);
                Program.Check(ReferenceEquals(host.SaidAbout[said], launcher), "...which the Console can select");
            }

            launcher.shown = new Sim.Entity(5, 9);
            fire();
            Program.Same(host.Sent, 1, "a command of an object that shows an entity is sent");
            Program.Same(host.SentType, host.Index("Fixture.Launcher_Fire"), "...as its command");
            Program.Same(host.SentTarget, new Sim.Entity(5, 9), "...to the entity the object shows");
            Program.Same(host.SentSize, 16, "...whole");
            Program.Check(*(int*)host.Bytes == 0 && *(float*)(host.Bytes + 4) == 1 && *(float*)(host.Bytes + 8) == 2 && *(float*)(host.Bytes + 12) == 3, "a Vector3 is written where the game has it");
            Program.Same(Allocated(fire, 1000), 0L, "a command's call allocates nothing");

            // Every kind of value, each where the game has it and in the width it has it
            var paint = Call(launcher, "Paint", new Sim.Entity(99, 98), Enum.ToObject(Team, 2), Enum.ToObject(Mood, 2), "red", true, new Sim.Entity(7, 8), 2.5, default(PurrNet.PlayerID));
            paint();
            Program.Same(host.SentType, host.Index("Fixture.Shots.Paint"), "a command the facts name is sent by that name");
            Program.Same(host.SentTarget, new Sim.Entity(5, 9), "an identity's command goes to its own entity, whatever its Entity parameter is handed");
            Program.Same(*(double*)host.Bytes, 2.5, "a double");
            Program.Check(*(ulong*)(host.Bytes + 8) == 7 && *(ulong*)(host.Bytes + 16) == 8, "an Entity");
            Program.Check(*(ulong*)(host.Bytes + 40) == 99 && *(ulong*)(host.Bytes + 48) == 98, "the first Entity is a value too");
            var held = *(int*)(host.Bytes + 24);
            Program.Same(held > 0 && held < host.Held.Length ? host.Held[held] : null, "red", "a text");
            Program.Same(*(int*)(host.Bytes + 32), 2, "an enum the game has wider than C#");
            Program.Same((int)*(host.Bytes + 36), 2, "an enum the game has narrower than C#");
            Program.Same((int)*(host.Bytes + 37), 1, "a bool");
            Program.Same(Allocated(paint, 1000), 0L, "...and none of it allocates");

            // What the match hands the method's code is no part of the call
            var sent = host.Sent;
            Call(launcher, "Push", 1.5f, null, null, null, default(Sim.Builtins.Random), default(PurrNet.PlayerID))();
            Program.Check(host.Sent == sent + 1 && host.SentType == host.Index("Fixture.Launcher_Push") && *(float*)host.Bytes == 1.5f, "a command with a World, a component, a singleton and a Random sends its value alone");

            // Another entity's simulated class: the entity its object shows, none for null (scenes.md's Hand.Take)
            var crate = (Sim.SimulatedIdentity)New(Body);
            crate.shown = new Sim.Entity(41, 42);
            sent = host.Sent;
            var take = Call(launcher, "Take", crate, 3);
            take();
            Program.Check(host.Sent == sent + 1 && host.SentType == host.Index("Fixture.Launcher_Take") && host.SentTarget == new Sim.Entity(5, 9), "a command taking another entity's simulated class is sent to its own entity");
            Program.Check(*(int*)host.Bytes == 3 && *(ulong*)(host.Bytes + 8) == 41 && *(ulong*)(host.Bytes + 16) == 42, "...with the entity the other object shows where the game has it");
            Program.Same(Allocated(take, 1000), 0L, "...allocating nothing");
            sent = host.Sent;
            Call(launcher, "Take", null, 1)();
            Program.Check(host.Sent == sent + 1 && *(ulong*)(host.Bytes + 8) == 0 && *(ulong*)(host.Bytes + 16) == 0, "...and no entity for null");

            // Lists of plain values use the same entry table as text, including the zero handle for none.
            sent = host.Sent;
            var orders = new List<int>();
            var queue = Call(launcher, "Queue", orders, default(PurrNet.PlayerID));
            queue();
            Program.Check(host.Sent == sent + 1 && host.HeldCount == 0 && *(long*)host.Bytes == 0, "an empty list has no entry");
            orders.AddRange(new[] { 2, 3, 4 });
            queue();
            orders[0] = 9;
            Program.Check(host.Sent == sent + 2 && host.SentTarget == launcher.shown && *(int*)host.Bytes == 1 && host.HeldBytes == 12
                && BitConverter.ToInt32(host.HeldItems, 0) == 2 && BitConverter.ToInt32(host.HeldItems, 4) == 3 && BitConverter.ToInt32(host.HeldItems, 8) == 4,
                "the command holds a copy of all three items in order");
            Program.Same(Allocated(queue, 1000), 0L, "a list command allocates nothing");

            var order = game.GetType("Fixture.Order", true);
            object Order(int team, int quantity)
            {
                var made = New(order);
                Put(made, "team", Enum.ToObject(Team, team));
                Put(made, "quantity", quantity);
                return made;
            }
            var more = (System.Collections.IList)New(typeof(List<>).MakeGenericType(order));
            more.Add(Order(1, 200));
            more.Add(Order(2, 300));
            var quote = New(game.GetType("Fixture.Quote", true));
            Put(quote, "prices", new[] { 5, 6 });
            Put(quote, "note", "urgent");
            var batch = Call(launcher, "OrderBatch", Order(2, 100), more, quote);
            host.HeldItems[7] = 123;
            batch();
            Program.Check(host.SentType == host.Index("Fixture.Launcher_OrderBatch") && host.SentTarget == launcher.shown
                && *(int*)(host.Bytes + 24) == 100 && host.Bytes[28] == 2, "a struct follows the game's field offsets and enum widths");
            fixed (byte* items = host.HeldItems)
            {
                Program.Check(host.HeldCount == 3 && host.HeldBytes == 24 && *(int*)(host.Bytes + 16) == 1 && *(int*)(host.Bytes + 8) == 2
                    && *(int*)host.Bytes == 3 && host.Held[3] == "urgent"
                    && *(int*)items == 200 && items[4] == 1 && items[7] == 0 && *(int*)(items + 8) == 300 && items[12] == 2
                    && *(int*)(items + 16) == 5 && *(int*)(items + 20) == 6, "a list of structs and a struct's array and text go to separate entries");
            }
            Program.Same(Allocated(batch, 1000), 0L, "a struct, list of structs and array allocate nothing");
            Call(launcher, "OrderBatch", Order(1, 50), null, null)();
            Program.Check(host.HeldCount == 0 && *(long*)host.Bytes == 0 && *(long*)(host.Bytes + 8) == 0 && *(long*)(host.Bytes + 16) == 0, "null text, lists and arrays have zero handles");
            host.Named("Fixture.Launcher_OrderBatch").Element["more"] = 4;
            host.Generation++;
            sent = host.Sent;
            said = host.Said.Count;
            batch();
            batch();
            Program.Check(host.Sent == sent && host.Said.Count == said + 1 && host.Said[said].Contains("`more`"), "a changed list stride is refused once");

            // A value a call can't pass: nothing sent, said once
            sent = host.Sent;
            said = host.Said.Count;
            var unsupported = Call(launcher, "QueueUnsupported", new List<string> { "hi" }, default(PurrNet.PlayerID));
            unsupported();
            unsupported();
            Program.Same(host.Sent, sent, "a command with a value a call can't pass is not sent");
            Program.Check(host.Said.Count == said + 1 && host.Said[said].Contains("Launcher.Queue") && host.Said[said].Contains("`orders`") && host.Said[said].Contains("can't pass"), "...which is said once");

            // Static commands: to the match, or to the entity the first Entity names
            Call(null, Rules.GetMethod("Restart", Any), 3, default(PurrNet.PlayerID), null)();
            Program.Check(host.SentType == host.Index("Fixture.Rules_Restart") && host.SentTarget == default && *(int*)host.Bytes == 3, "a static command is sent to the match");
            var kick = Call(null, Rules.GetMethod("Kick", Any), new Sim.Entity(1, 2), 4f, Enum.ToObject(Team, 1), default(PurrNet.PlayerID));
            kick();
            Program.Check(host.SentType == host.Index("Fixture.Rules_Kick") && host.SentTarget == new Sim.Entity(1, 2) && *(float*)host.Bytes == 4 && *(host.Bytes + 4) == 1, "a static command with an Entity is sent to it");
            Program.Same(Allocated(kick, 1000), 0L, "a static command's call allocates nothing");

            // The game doesn't take it (no match yet): said once
            host.Refuse = true;
            said = host.Said.Count;
            fire();
            fire();
            Program.Check(host.Said.Count == said + 1 && host.Said[said].Contains("Launcher.Fire wasn't sent: " + host.Why), "a command the game doesn't take is said once");
            host.Refuse = false;

            // Another build of the game: each command is found again, where it now is
            Schema(host);
            var laid = host.Named("Fixture.Launcher_Fire");
            laid.Fields[0] = ("toward", 0, 12, "float");
            host.Types.RemoveAll(t => t.Name == "Fixture.Rules_Kick");
            host.Generation++;
            fire();
            Program.Check(host.SentType == host.Index("Fixture.Launcher_Fire") && *(float*)host.Bytes == 1 && *(float*)(host.Bytes + 8) == 3 && *(int*)(host.Bytes + 12) == 0, "after another build, a command is written where the game now has it");
            sent = host.Sent;
            said = host.Said.Count;
            kick();
            kick();
            Program.Same(host.Sent, sent, "a command the running game hasn't is not sent");
            Program.Check(host.Said.Count == said + 1 && host.Said[said].Contains("Rules.Kick") && host.Said[said].Contains("has no command `Fixture.Rules_Kick`") && host.Said[said].Contains("Build the game again"), "...which is said once, with what to do");
            // ...and one whose value the game has otherwise
            Schema(host);
            host.Named("Fixture.Launcher_Fire").Fields[0] = ("toward", 0, 16, "float");
            host.Generation++;
            sent = host.Sent;
            said = host.Said.Count;
            fire();
            Program.Check(host.Sent == sent && host.Said.Count == said + 1 && host.Said[said].Contains("`toward` is float of 16 bytes"), "a command whose value the game has in another size is not sent, and said");
            Schema(host);
            host.Generation++;
        }

        // ---- The match's players ----

        // A PlayerID of the simulation is the player's place in the match: plain C# is handed PurrNet's player of that
        // place, and a write or a command hands the simulation the place of a PurrNet player
        static void Players(Host host)
        {
            Schema(host);
            host.Generation++;
            Sim.IdentityHost.Current = host;
            Sim.IdentityWeave.Forget();
            host.Players.Clear();
            host.Players[1] = 7;
            host.Players[2] = 9;

            var seat = Sim.IdentityWeave.Classes[Seat];
            // player, the struct's player, as players (6), a list of them (16 + 6), and numbers (0)
            Program.Same(string.Join(" ", seat.Fields.Zip(seat.Kinds, (field, kind) => field + "/" + kind)), "player/6 waiting/22 turn.player/6 turn.round/0 given/0", "Seat's values and their kinds in C#");
            Program.Same(string.Join(" ", (seat.Sent ?? new string[0]).Zip(seat.SentKinds ?? new int[0], (field, kind) => field + "/" + kind)), "watched/38", "a [Local] player the simulation's code reads is sent as a place of this machine's");
            seat.Resolve(host, NoReads, NoTypes, Sim.IdentityWeave.WrittenTypes);
            Program.Check(seat.Schema == host.Index("Fixture.Seat") && seat.Watched && seat.Written, "Seat is found in the running game, for its fill and its writes");

            var one = (Sim.SimulatedIdentity)New(Seat);
            seat.Room(1);
            seat.Shown[0] = one;
            seat.Count = 1;
            var laid = host.Named("Fixture.Seat");
            var turn = host.Named("Fixture.Turn");
            var local = host.Named("Fixture.Seat.local");
            var row = (byte*)Marshal.AllocHGlobal(laid.Size + 8);
            var lists = (uint*)Marshal.AllocHGlobal(16);
            var bytes = (byte*)Marshal.AllocHGlobal(local.Size + 8);
            try
            {
                new Span<byte>(row, laid.Size + 8).Clear();
                *(uint*)(row + laid.At("player")) = 2;
                *(uint*)(row + laid.At("turn") + turn.At("player")) = 1;
                *(int*)(row + laid.At("turn") + turn.At("round")) = 4;
                // waiting: the two players, none, and a place nobody has
                *(int*)(row + laid.At("waiting")) = 3;
                lists[0] = 1;
                lists[1] = 2;
                lists[2] = 0;
                lists[3] = 5;
                host.Lists[3] = ((IntPtr)lists, 16);
                seat.Rows[0] = (IntPtr)row;
                seat.Fill();
                Program.Check(Got(one, "player") is PurrNet.PlayerID has && has.id.value == 9 && !has.isBot, "a field is PurrNet's player of the place the match has");
                var waiting = ((System.Collections.IEnumerable)Got(one, "waiting")).Cast<PurrNet.PlayerID>().Select(p => p.id.value).ToList();
                Program.Same(string.Join(" ", waiting), "7 9 0 0", "a list's elements each the player of its place, none and a place nobody has PurrNet's default");
                Program.Check(Inner(one, "turn", "player") is PurrNet.PlayerID turned && turned.id.value == 7 && (int)Inner(one, "turn", "round") == 4, "a struct's player and number");
                Invoke(one, "Update");
                Program.Same((int)Got(one, "seen"), 9 + 7 + 9, "plain C# reads PurrNet's own id of each");
                Program.Check(Got(one, "watched") is PurrNet.PlayerID watched && watched.id.value == 7, "...and writes a [Local] field with one");
                Program.Same(Allocated(() => seat.Fill(), 1000), 0L, "a fill of players allocates nothing once its list is there");
                *(uint*)(row + laid.At("player")) = 0;
                seat.Fill();
                Program.Check(Got(one, "player") is PurrNet.PlayerID nobody && nobody == default, "no player is PurrNet's default");

                // A [Local] player is written as its place
                new Span<byte>(bytes, local.Size + 8).Fill(0xEE);
                seat.Put(one, (IntPtr)bytes, one.wrote);
                Program.Same(*(uint*)(bytes + local.At("watched")), 1u, "a [Local] player is written as the place of PurrNet's player");
                Program.Check(*(uint*)(bytes + local.At("seen")) == 0xEEEEEEEE, "...and nothing else is written");
                Put(one, "watched", new PurrNet.PlayerID(55, false));
                seat.Put(one, (IntPtr)bytes, 1);
                Program.Same(*(uint*)(bytes + local.At("watched")), 0u, "a player the match hasn't is none");

                // A command's player is sent as its place
                one.shown = new Sim.Entity(4, 5);
                var give = Call(one, "Give", new PurrNet.PlayerID(9, false), 3, default(PurrNet.PlayerID));
                give();
                Program.Check(host.SentType == host.Index("Fixture.Seat_Give") && host.SentTarget == new Sim.Entity(4, 5) && *(int*)host.Bytes == 3 && *(uint*)(host.Bytes + 4) == 2,
                    "a command's player is sent as its place, where the game has it");
                Program.Same(Allocated(give, 1000), 0L, "...allocating nothing");
                Call(one, "Give", default(PurrNet.PlayerID), 1, default(PurrNet.PlayerID))();
                Program.Check(host.SentType == host.Index("Fixture.Seat_Give") && *(uint*)(host.Bytes + 4) == 0, "a command handed PurrNet's default, its server, sends no player");

                // A line shown once is handed the player of its value's place (PurrShown: the value's offset)
                var values = new Sim.ShownValues((IntPtr)row, new[] { laid.At("turn") + turn.At("player") });
                Program.Check(values.Player(0).id.value == 7, "a shown line's value is the player of its place");

                // SimulatedIdentity.owner and SimulatedIdentity.isOwner in plain C# (zero-alloc, lazy Owner lookup)
                var askedBefore = host.OwnerAsked;
                Program.Check(one.owner == default, "an unbound identity has no owner");
                Program.Check(!one.isOwner, "an unbound identity is not owned by this machine");
                Program.Same(host.OwnerAsked, askedBefore, "an unbound identity does not ask the host for Owner");

                var view = new object();
                one.view = view;
                host.LocalPlayerPlace = 1;
                Program.Check(one.owner == default, "an unowned entity has default owner");
                Program.Check(!one.isOwner, "an unowned entity is not owned by this machine");

                host.Owners[view] = 1;
                Program.Check(one.owner == new PurrNet.PlayerID(7, false), "owner maps the entity's match place to PurrNet's PlayerID");
                Program.Check(one.isOwner, "isOwner is true when the entity's Owner matches this machine's local player");
                Program.Same(Allocated(() => { _ = one.owner; _ = one.isOwner; }, 1000), 0L, "reading owner and isOwner allocates nothing");

                host.Owners[view] = 2;
                Program.Check(one.owner == new PurrNet.PlayerID(9, false), "owner maps another player's match place to PurrNet's PlayerID");
                Program.Check(!one.isOwner, "isOwner is false when another player owns the entity");

                host.LocalPlayerPlace = 0;
                Program.Check(one.owner == new PurrNet.PlayerID(9, false), "owner still maps when this machine has no local player");
                Program.Check(!one.isOwner, "isOwner is false when this machine has no local player");

                // With no game running there are no players: PurrNet's default
                Sim.IdentityHost.Current = null;
                Program.Check(one.owner == default && !one.isOwner, "with no game running, owner is default and isOwner is false");
                Program.Check(Sim.IdentityWeave.Player((IntPtr)row, laid.At("turn") + turn.At("player") | 4 << 24) == default, "with no game running, a place is no player");
            }
            finally
            {
                one.view = null;
                host.Owners.Clear();
                host.LocalPlayerPlace = 0;
                Sim.IdentityHost.Current = host;
                seat.Rows[0] = IntPtr.Zero;
                seat.Count = 0;
                Sim.IdentityWeave.Forget();
                Marshal.FreeHGlobal((IntPtr)row);
                Marshal.FreeHGlobal((IntPtr)lists);
                Marshal.FreeHGlobal((IntPtr)bytes);
            }
        }

        // A character of the match's is C#'s own in a field, a list and a struct, and a write or a command hands the
        // simulation the match's
        // The modules scripts share: a generic struct's fields, and a reference to an object of any simulated class
        static unsafe void Modules(Host host)
        {
            Sim.IdentityHost.Current = host;
            Sim.IdentityWeave.Forget();
            var kit = Sim.IdentityWeave.Classes[Kit];
            Program.Same(string.Join(" ", kit.Fields.Zip(kit.Kinds, (field, kind) => field + "/" + kind)),
                "bone.value/0 bone.sets/0 nose.value/0 nose.sets/0 leash.last/4 leash.pull.value/0 leash.pull.sets/0 near/4 met/20 bones/23 bones[].value/0 bones[].sets/0", "Kit's values and their kinds in C#");
            kit.Resolve(host, NoReads, NoTypes, NoTypes);
            Program.Check(kit.Schema == host.Index("Fixture.Kit") && kit.Watched, "Kit is found in the running game, its generic structs' values too");

            var puck = Sim.IdentityWeave.All.First(c => c.Type.Name == "Puck");
            puck.Resolve(host, NoReads, new HashSet<Type> { typeof(Sim.SimulatedIdentity) }, NoTypes);
            Program.Check(puck.Asked, "a field typed SimulatedIdentity has every class followed, as it may be any");

            var one = (Sim.SimulatedIdentity)New(Kit);
            var seat = (Sim.SimulatedIdentity)New(Seat);
            var sign = (Sim.SimulatedIdentity)New(Sign);
            seat.shown = new Sim.Entity(71, 72);
            sign.shown = new Sim.Entity(73, 74);
            host.Shown[seat.shown] = new[] { seat };
            host.Shown[sign.shown] = new[] { sign };
            kit.Room(1);
            kit.Shown[0] = one;
            kit.Count = 1;
            var laid = host.Named("Fixture.Kit");
            var leash = host.Named("Fixture.Leash");
            var row = (byte*)Marshal.AllocHGlobal(laid.Size + 8);
            var lists = (byte*)Marshal.AllocHGlobal(48);
            try
            {
                new Span<byte>(row, laid.Size + 8).Clear();
                *(int*)(row + laid.At("bone")) = 2;
                *(int*)(row + laid.At("bone") + 4) = 5;
                *(float*)(row + laid.At("nose") + 8) = 0.5f; // y
                *(ulong*)(row + laid.At("leash") + leash.At("last")) = 73;
                *(ulong*)(row + laid.At("leash") + leash.At("last") + 8) = 74;
                *(float*)(row + laid.At("leash") + leash.At("pull") + 4) = 0.25f;
                *(ulong*)(row + laid.At("near")) = 71;
                *(ulong*)(row + laid.At("near") + 8) = 72;
                *(int*)(row + laid.At("met")) = 8;
                ((ulong*)lists)[0] = 73;
                ((ulong*)lists)[1] = 74;
                ((ulong*)lists)[2] = 71;
                ((ulong*)lists)[3] = 72;
                host.Lists[8] = ((IntPtr)lists, 32);
                *(int*)(row + laid.At("bones")) = 9;
                ((int*)lists)[8] = 1;
                ((int*)lists)[9] = 40;
                host.Lists[9] = ((IntPtr)(lists + 32), 8);
                kit.Rows[0] = (IntPtr)row;
                kit.Fill();
                Program.Check((int)Inner(one, "bone", "value") == 5 && (int)Inner(one, "bone", "sets") == 2, "a generic struct's fields are the match's");
                Program.Check(ReferenceEquals(Got(one, "near"), seat), "a SimulatedIdentity field is the object showing the entity, of whichever class");
                Program.Check(ReferenceEquals(Inner(one, "leash", "last"), sign), "...in a struct too");
                var met = ((System.Collections.IEnumerable)Got(one, "met")).Cast<object>().ToList();
                Program.Check(met.Count == 2 && ReferenceEquals(met[0], sign) && ReferenceEquals(met[1], seat), "...and in a list, objects of two classes");
                Invoke(one, "Update");
                Program.Same((float)Got(one, "seen"), 5 + 0.5f + 0.25f + 1000 + 100 + 2 + 40, "plain C# reads them all");
                Program.Same(Allocated(() => kit.Fill(), 1000), 0L, "a fill of them allocates nothing once its lists are there");
                *(ulong*)(row + laid.At("near")) = 0;
                *(ulong*)(row + laid.At("near") + 8) = 0;
                kit.Fill();
                Program.Check(ReferenceEquals(Got(one, "near"), null), "none is null");

                // A command that takes one sends the entity its object shows, whichever class the object has
                one.shown = new Sim.Entity(75, 76);
                int sent = host.Sent;
                var leashed = Call(one, "Leashed", sign);
                leashed();
                Program.Check(host.Sent == sent + 1 && host.SentType == host.Index("Fixture.Kit_Leashed") && host.SentTarget == one.shown
                    && *(ulong*)host.Bytes == 73 && *(ulong*)(host.Bytes + 8) == 74, "a command taking a SimulatedIdentity sends the entity the object shows");
                Program.Same(Allocated(leashed, 1000), 0L, "...allocating nothing");
                Call(one, "Leashed", new object[] { null })();
                Program.Check(*(ulong*)host.Bytes == 0 && *(ulong*)(host.Bytes + 8) == 0, "...and no entity for null");
            }
            finally
            {
                Marshal.FreeHGlobal((IntPtr)row);
                Marshal.FreeHGlobal((IntPtr)lists);
            }
        }

        static void Letters(Host host)
        {
            Schema(host);
            host.Generation++;
            Sim.IdentityHost.Current = host;
            Sim.IdentityWeave.Forget();

            var sign = Sim.IdentityWeave.Classes[Sign];
            Program.Same(string.Join(" ", sign.Fields.Zip(sign.Kinds, (field, kind) => field + "/" + kind)), "letter/9 word/25 last.key/9 last.at/0", "Sign's values and their kinds in C#");
            Program.Same(string.Join(" ", (sign.Sent ?? new string[0]).Zip(sign.SentKinds ?? new int[0], (field, kind) => field + "/" + kind)), "cursor/41", "a [Local] character the simulation's code reads is sent");
            sign.Resolve(host, NoReads, NoTypes, Sim.IdentityWeave.WrittenTypes);
            Program.Check(sign.Filling == 1 && sign.Written, "Sign is found in the running game, for its fill and its writes: " + string.Join(" ", host.Said.Where(s => s.Contains("Sign"))));

            var one = (Sim.SimulatedIdentity)New(Sign);
            sign.Room(1);
            sign.Shown[0] = one;
            sign.Count = 1;
            var laid = host.Named("Fixture.Sign");
            var stroke = host.Named("Fixture.Stroke");
            var local = host.Named("Fixture.Sign.local");
            var row = (byte*)Marshal.AllocHGlobal(laid.Size + 8);
            var lists = (uint*)Marshal.AllocHGlobal(16);
            var bytes = (byte*)Marshal.AllocHGlobal(local.Size + 8);
            try
            {
                new Span<byte>(row, laid.Size + 8).Clear();
                *(uint*)(row + laid.At("letter")) = '\u00e9';
                *(uint*)(row + laid.At("last") + stroke.At("key")) = 'k';
                *(int*)(row + laid.At("last") + stroke.At("at")) = 7;
                // A character past C#'s own (an emoji) is the one Unicode has for what can't be written
                *(int*)(row + laid.At("word")) = 2;
                lists[0] = 'h';
                lists[1] = 'i';
                lists[2] = 0x1F600;
                host.Lists[2] = ((IntPtr)lists, 12);
                sign.Rows[0] = (IntPtr)row;
                sign.Fill();
                Program.Same((char)Got(one, "letter"), '\u00e9', "a field");
                Program.Same(new string(((List<char>)Got(one, "word")).ToArray()), "hi\ufffd", "a list's elements");
                Program.Check((char)Inner(one, "last", "key") == 'k' && (int)Inner(one, "last", "at") == 7, "a struct's character and number");
                Invoke(one, "Update");
                Program.Same((string)Got(one, "shown"), "\u00e9:hi\ufffd:k7", "plain C# reads each");
                Program.Same(Allocated(() => sign.Fill(), 1000), 0L, "a fill of characters allocates nothing once its list is there");

                new Span<byte>(bytes, local.Size + 8).Fill(0xEE);
                sign.Put(one, (IntPtr)bytes, one.wrote);
                Program.Same(*(uint*)(bytes + local.At("cursor")), (uint)'k', "a [Local] character is written whole, as the match has one");

                one.shown = new Sim.Entity(4, 5);
                var then = new List<char> { 'a', '\u00e9' };
                var press = Call(one, "Press", '\u20ac', then, default(PurrNet.PlayerID));
                press();
                Program.Check(host.SentType == host.Index("Fixture.Sign_Press") && *(uint*)(host.Bytes + 8) == '\u20ac' && *(int*)host.Bytes == 1 && host.HeldBytes == 8
                    && BitConverter.ToInt32(host.HeldItems, 0) == 'a' && BitConverter.ToInt32(host.HeldItems, 4) == '\u00e9', "a command's character, and a list of them");
                Program.Same(Allocated(press, 1000), 0L, "...allocating nothing");

                var values = new Sim.ShownValues((IntPtr)row, new[] { laid.At("letter") });
                Program.Same(values.Char(0), '\u00e9', "a shown line's value");
            }
            finally
            {
                sign.Rows[0] = IntPtr.Zero;
                sign.Count = 0;
                Sim.IdentityWeave.Forget();
                Marshal.FreeHGlobal((IntPtr)row);
                Marshal.FreeHGlobal((IntPtr)lists);
                Marshal.FreeHGlobal((IntPtr)bytes);
            }
        }

        // ---- The game's ScriptableObject assets ----

        // A field typed by a ScriptableObject class of the game's holds its data type's row: plain C# is handed the
        // asset the build baked that row from, and a write or a command hands the simulation the asset's row
        static void Assets(Host host)
        {
            Schema(host);
            host.Generation++;
            Sim.IdentityHost.Current = host;
            Sim.IdentityWeave.Forget();
            var basic = (UnityEngine.Object)New(Blueprint);
            var missile = (UnityEngine.Object)New(Blueprint);
            basic.name = "Basic";
            missile.name = "Missile";
            Put(basic, "cost", 100);
            Put(missile, "cost", 150);
            Put(basic, "upgrade", missile);
            host.AssetsOf[Blueprint] = new UnityEngine.Object[] { null, basic, missile };
            host.AssetsAsked = 0;
            host.Baked++;

            var tower = Sim.IdentityWeave.Classes[Tower];
            // blueprint, owned, the struct's blueprint, as rows (5), a list of them (16 + 5), and numbers (0)
            Program.Same(string.Join(" ", tower.Fields.Zip(tower.Kinds, (field, kind) => field + "/" + kind)), "blueprint/5 owned/21 deal.blueprint/5 deal.discount/0 bought/0", "Tower's values and their kinds in C#");
            Program.Same(tower.Read, 4, "...of which plain C# reads four");
            Program.Same(string.Join(" ", (tower.Sent ?? new string[0]).Zip(tower.SentKinds ?? new int[0], (field, kind) => field + "/" + kind)), "hovered/37 Shine/32", "a [Local] asset the simulation's code reads is sent as a row of this machine's");
            tower.Resolve(host, NoReads, NoTypes, Sim.IdentityWeave.WrittenTypes);
            Program.Check(tower.Schema == host.Index("Fixture.Tower") && tower.Watched && tower.Written, "Tower is found in the running game, for its fill and its writes");

            var one = (Sim.SimulatedIdentity)New(Tower);
            tower.Room(1);
            tower.Shown[0] = one;
            tower.Count = 1;
            var laid = host.Named("Fixture.Tower");
            var deal = host.Named("Fixture.Deal");
            var local = host.Named("Fixture.Tower.local");
            var row = (byte*)Marshal.AllocHGlobal(laid.Size + 8);
            var lists = (byte*)Marshal.AllocHGlobal(16);
            var bytes = (byte*)Marshal.AllocHGlobal(local.Size + 8);
            try
            {
                new Span<byte>(row, laid.Size + 8).Clear();
                row[laid.At("blueprint")] = 2;
                row[laid.At("deal") + deal.At("blueprint")] = 1;
                *(int*)(row + laid.At("deal") + deal.At("discount")) = 30;
                // owned: Basic, Missile, none, and a number past the rows
                *(int*)(row + laid.At("owned")) = 3;
                lists[0] = 1;
                lists[1] = 2;
                lists[2] = 0;
                lists[3] = 9;
                host.Lists[3] = ((IntPtr)lists, 4);
                tower.Rows[0] = (IntPtr)row;
                tower.Fill();
                Program.Check(ReferenceEquals(Got(one, "blueprint"), missile), "a field of the asset class is the asset its row was baked from");
                var owned = ((System.Collections.IEnumerable)Got(one, "owned")).Cast<object>().ToList();
                Program.Check(owned.Count == 4 && ReferenceEquals(owned[0], basic) && ReferenceEquals(owned[1], missile) && owned[2] == null && owned[3] == null,
                    "a list's elements each the asset of its row, none and a number past the rows null");
                Program.Check(ReferenceEquals(Inner(one, "deal", "blueprint"), basic) && (int)Inner(one, "deal", "discount") == 30, "a struct's asset and number");
                Program.Same(host.AssetsAsked, 1, "the assets are asked of the running game once for the class");
                Invoke(one, "Update");
                Program.Same((int)Got(one, "price"), 150 + 100 + 150 - 30, "plain C# reads each asset's own fields");
                Program.Check(ReferenceEquals(Got(one, "hovered"), missile), "...and writes a [Local] field with one");
                Program.Same(one.wrote, 1ul << 0 | 1ul << 2, "...and an auto-property's [field: Local], through the setter the compiler wrote, is said written");
                Program.Same(Allocated(() => tower.Fill(), 1000), 0L, "a fill of assets allocates nothing once its list is there");
                row[laid.At("blueprint")] = 0;
                tower.Fill();
                Program.Check(Got(one, "blueprint") == null, "a row of none is null");

                // Another build's: the same rows' numbers may be other assets, which are asked for again only then
                var other = (UnityEngine.Object)New(Blueprint);
                other.name = "Other";
                host.AssetsOf[Blueprint] = new UnityEngine.Object[] { null, other, basic, missile };
                row[laid.At("blueprint")] = 2;
                tower.Fill();
                Program.Check(ReferenceEquals(Got(one, "blueprint"), missile) && host.AssetsAsked == 1, "the assets the class was handed hold while the build is the same one");
                host.Baked++;
                tower.Fill();
                Program.Check(ReferenceEquals(Got(one, "blueprint"), basic) && host.AssetsAsked == 2, "...and another build's are asked for and handed");

                // A [Local] asset is written as its row's number, in the width the game has it
                new Span<byte>(bytes, local.Size + 8).Fill(0xEE);
                tower.Put(one, (IntPtr)bytes, one.wrote);
                Program.Same(*(ushort*)(bytes + local.At("hovered")), (ushort)3, "a [Local] asset is written as the row the build baked it as, in two bytes");
                Program.Check(*(uint*)(bytes + local.At("price")) == 0xEEEEEEEE && bytes[local.At("hovered") + 2] == 0xEE, "...and nothing else is written");
                Program.Same(*(int*)(bytes + local.At("Shine")), 1, "an auto-property's [field: Local] is written where the game has it");
                Put(one, "hovered", null);
                tower.Put(one, (IntPtr)bytes, 1);
                Program.Same(*(ushort*)(bytes + local.At("hovered")), (ushort)0, "null is none");
                // An asset the build has no row of: none, said once, about the asset
                var made = (UnityEngine.Object)New(Blueprint);
                made.name = "Made";
                Put(one, "hovered", made);
                var said = host.Said.Count;
                tower.Put(one, (IntPtr)bytes, 1);
                tower.Put(one, (IntPtr)bytes, 1);
                Program.Same(*(ushort*)(bytes + local.At("hovered")), (ushort)0, "an asset of no row is none");
                Program.Check(host.Said.Count == said + 1 && host.Said[said].Contains("Made isn't a Blueprint asset the game was built with") && host.Said[said].Contains("Use a Blueprint asset from the project's Assets folder")
                              && ReferenceEquals(host.SaidAbout[said], made), "...which is said once, with what to do, about the asset: " + (host.Said.Count > said ? host.Said[said] : "(nothing said)"));

                // A command's asset is sent as its row's number
                one.shown = new Sim.Entity(4, 5);
                var buy = Call(one, "Buy", missile, 3, default(PurrNet.PlayerID));
                buy();
                Program.Check(host.SentType == host.Index("Fixture.Tower_Buy") && host.SentTarget == new Sim.Entity(4, 5) && *(int*)host.Bytes == 3 && host.Bytes[4] == 3,
                    "a command's asset is sent as its row, where and as wide as the game has it");
                Program.Same(Allocated(buy, 1000), 0L, "...allocating nothing");
                Call(one, "Buy", null, 1, default(PurrNet.PlayerID))();
                Program.Check(host.SentType == host.Index("Fixture.Tower_Buy") && host.Bytes[4] == 0, "a command handed null sends none");

                // A line shown once is handed the asset of its value's row (PurrShown: an enum's offset, with its width)
                var values = new Sim.ShownValues((IntPtr)row, new[] { laid.At("blueprint") | 1 << 24 });
                var shown = typeof(Sim.ShownValues).GetMethod("Row").MakeGenericMethod(Blueprint).Invoke(values, new object[] { 0 });
                Program.Check(ReferenceEquals(shown, basic), "a shown line's value is the asset of its row");
                // With no game running there are no rows: null
                Sim.IdentityHost.Current = null;
                var none = typeof(Sim.IdentityWeave).GetMethod("Row").MakeGenericMethod(Blueprint).Invoke(null, new object[] { (IntPtr)row, laid.At("blueprint") | 1 << 24 });
                Program.Check(none == null, "with no game running, a row is no asset");
            }
            finally
            {
                Sim.IdentityHost.Current = host;
                tower.Rows[0] = IntPtr.Zero;
                tower.Count = 0;
                Sim.IdentityWeave.Forget();
                Marshal.FreeHGlobal((IntPtr)row);
                Marshal.FreeHGlobal((IntPtr)lists);
                Marshal.FreeHGlobal((IntPtr)bytes);
            }
        }

        // ---- GetComponent of a simulated class ----

        static void Asked(Host host)
        {
            var launcher = (Sim.SimulatedIdentity)New(Launcher);
            var body = (Sim.SimulatedIdentity)New(Body);
            var tag = (Sim.SimulatedIdentity)New(Tag);
            // Showing no entity, Unity's own answer (the stand-in for Unity has no component to give)
            Invoke(launcher, "Update");
            Program.Same((int)Got(launcher, "found"), 0, "an object that shows no entity is asked as Unity asks");
            launcher.beside = new[] { launcher, body };
            body.beside = launcher.beside;
            Invoke(launcher, "Update");
            Program.Same((int)Got(launcher, "found"), 1, "a class the entity has is found, and one it hasn't is not");
            Program.Check(ReferenceEquals(Got(launcher, "body"), body), "...as the object's own");
            // Lost: the class stays on the object, and no question finds it
            body.lost = true;
            Invoke(launcher, "Update");
            Program.Same((int)Got(launcher, "found"), 0, "a class the entity lost is not found");
            Program.Check(Got(launcher, "body") == null, "...and GetComponent of it is null");
            body.lost = false;
            launcher.beside = new[] { launcher, body, tag };
            Invoke(launcher, "Update");
            Program.Same((int)Got(launcher, "found"), 11, "a class the entity gained is found");
            tag.lost = true;
            Invoke(launcher, "Update");
            Program.Same((int)Got(launcher, "found"), 1, "...until it loses it");

            // The questions asked of the GameObject are compiled, and get as far as Unity's own (which the stand-in
            // hasn't): the method was valid to run
            var reached = false;
            try
            {
                Invoke(launcher, "LateUpdate");
            }
            catch (TargetInvocationException e) when (e.InnerException is NullReferenceException)
            {
                reached = true;
            }
            Program.Check(reached, "the questions asked of a GameObject run as far as Unity's own");

            // Another assembly's plain script: reads the fields it said it reads, and asks for a class
            var hud = New(Hud);
            var quiet = New(Quiet);
            Put(quiet, "value", 3);
            Put(body, "unread", 0.5f);
            Put(body, "<Score>k__BackingField", 10);
            Put(body, "mass", 2f);
            Put(hud, "quiet", quiet);
            Put(hud, "body", body);
            body.beside = new[] { body, tag };
            tag.lost = false;
            Invoke(hud, "Update");
            Program.Same((float)Got(hud, "shown"), 15.5f, "another assembly's script reads the classes' fields");
            Program.Same((bool)Got(hud, "tagged"), true, "...and its GetComponent is answered for the entity");
            Program.Check(ReferenceEquals(Got(hud, "pointed"), Got(body, "partner")), "...and a reference by its class is the one the frame stored");
            tag.lost = true;
            Invoke(hud, "Update");
            Program.Same((bool)Got(hud, "tagged"), false, "...where it lost the class too");

            // An Entity's own questions, in plain C#: answered from the frame
            var watcher = New(Watcher);
            var entity = new Sim.Entity(40, 41);
            Put(watcher, "asked", entity);
            Sim.IdentityHost.Current = null;
            Invoke(watcher, "Ask");
            Program.Check(Got(watcher, "askedBody") == null && !(bool)Got(watcher, "askedHas") && !(bool)Got(watcher, "askedTagged") && !(bool)Got(watcher, "askedArmored"), "with no game running, an Entity has nothing, and asking throws nothing");
            Sim.IdentityHost.Current = host;
            Invoke(watcher, "Ask");
            Program.Check(Got(watcher, "askedBody") == null && !(bool)Got(watcher, "askedHas") && !(bool)Got(watcher, "askedArmored"), "an entity the frame hasn't has nothing");
            tag.lost = false;
            host.Shown[entity] = new[] { tag, body };
            host.Entities[entity] = new HashSet<int> { host.Index("Fixture.Body"), host.Index("Fixture.Tag"), host.Index("Fixture.Armor") };
            var armor = Activator.CreateInstance(Armor);
            Armor.GetField("plates").SetValue(armor, 3);
            host.Values[(entity, Armor)] = armor;
            Invoke(watcher, "Ask");
            Program.Check(ReferenceEquals(Got(watcher, "askedBody"), body), "an Entity's GetComponent of a simulated class is the one on the GameObject showing it");
            Program.Check((bool)Got(watcher, "askedHas") && (bool)Got(watcher, "askedTagged"), "...its HasComponent and TryGetComponent too");
            Program.Same((int)Inner(watcher, "armor", "plates"), 3, "an Entity's GetComponent of a component that is a struct is its value this frame");
            Program.Check((bool)Got(watcher, "askedArmored"), "...its TryGetComponent and HasComponent too");
            body.lost = true;
            host.Values.Remove((entity, Armor));
            host.Entities[entity].Remove(host.Index("Fixture.Armor"));
            Invoke(watcher, "Ask");
            Program.Check(Got(watcher, "askedBody") == null, "a class the entity lost is not found through its Entity");
            Program.Check((int)Inner(watcher, "armor", "plates") == 0 && !(bool)Got(watcher, "askedArmored"), "a struct the entity hasn't is its default");
            body.lost = false;
            Put(watcher, "asked", default(Sim.Entity));
            Invoke(watcher, "Ask");
            Program.Check(Got(watcher, "askedBody") == null && !(bool)Got(watcher, "askedHas"), "no entity has nothing");
            // A question of a type the method is handed still throws, as the API has it: nothing wove it
            var threw = false;
            try
            {
                Watcher.GetMethod("Has", Any).MakeGenericMethod(Armor).Invoke(null, new object[] { entity });
            }
            catch (TargetInvocationException e) when (e.InnerException is InvalidOperationException)
            {
                threw = true;
            }
            Program.Check(threw, "an Entity's question of a type its method takes is the API's own, which says it is the simulation's");
        }

        // A class the runtime adds to an object that is awake is told its entity as Unity makes it, so its Awake and
        // OnEnable (which run inside AddComponent) already know it; no other class made meanwhile takes it
        static void Added()
        {
            var view = new object();
            Sim.IdentityHost.AddingType = Body;
            Sim.IdentityHost.AddingEntity = new Sim.Entity(3, 4);
            Sim.IdentityHost.AddingView = view;
            var bystander = (Sim.SimulatedIdentity)New(Tag);
            Program.Check(bystander.shown == default && bystander.view == null && Sim.IdentityHost.AddingType == Body, "a class of another type made meanwhile is told nothing");
            var added = (Sim.SimulatedIdentity)New(Body);
            Program.Check(added.shown == new Sim.Entity(3, 4) && ReferenceEquals(added.view, view), "the class being added knows its entity as it is made");
            Program.Check(Sim.IdentityHost.AddingType == null, "...once");
            var next = (Sim.SimulatedIdentity)New(Body);
            Program.Check(next.shown == default && next.view == null, "the next one made is told nothing");
        }
    }
}
