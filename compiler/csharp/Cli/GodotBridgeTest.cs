extern alias godotapi;
extern alias godotstubs;

using System;
using System.Collections.Generic;
using GodotCollections = godotstubs::Godot.Collections;
using GodotNode = godotstubs::Godot.Node;
using GApi = godotapi::PurrNet.Cheetah;

/// <summary>
/// Runtime verification of PurrGodotBridge + simulated nodes host dispatch
/// (_PurrSetEntity, [View], [On&lt;T&gt;, Local], [Verified], entity/global Subscribe&lt;T&gt;,
/// _PurrPlayOnce, a static [ViewCall]'s dispatch, and Node child hierarchy traversal).
/// </summary>
static class GodotBridgeTest
{
#pragma warning disable CS0649
    struct Clue : GApi.IComponent { public int Digit; }

    struct PingEvent : GApi.IEvent
    {
        public int Value;
        public string Label;
        public char Mark;
    }

    struct GlobalRoundEvent : GApi.IEvent
    {
        public int Round;
    }
#pragma warning restore CS0649

#pragma warning disable CS0649
    // Classes of the game's own, which the match keeps as structs. None of their code runs as one is made: the constructor of a
    // Thing would say so
    sealed class Thing
    {
        public static int Made;
        public int Id;
        public int Marks { get; }
        public List<int> Notes;
        public Thing(int id) { Id = id; Made++; }
    }

    abstract class Mood
    {
        public int Since = 1;
        int hidden;
        public int Hidden => hidden;
    }

    sealed class Calm : Mood { }

    sealed class Angry : Mood
    {
        public int Level { get; private set; } = 3;
        public Thing With;
        public Action Done;
    }

    struct Pouch { public int Count; public Thing Thing; }

#pragma warning restore CS0649

    // The runner's side of it: the classes of each family, as the game's schema names them
    sealed class Runner : GodotNode
    {
        public int Asked;

        public override godotstubs::Godot.Variant Call(godotstubs::Godot.StringName method, params godotstubs::Godot.Variant[] args)
        {
            if (method.ToString() != "_csharp_families") return default;
            Asked++;
            return new GodotCollections.Array
            {
                new GodotCollections.Dictionary { ["tag"] = "kind", ["classes"] = new[] { "Another.One" } },
                new GodotCollections.Dictionary { ["tag"] = "kind1", ["classes"] = new[] { "GodotBridgeTest.Calm", "GodotBridgeTest.Angry" } },
            };
        }
    }

    sealed class TestActor : GApi.SimulatedIdentity, GApi.IShownOnce
    {
        public Thing Held = new Thing(1);
        public List<Thing> Things = new List<Thing>();
        public Dictionary<string, Thing> Named = new Dictionary<string, Thing>();
        public Queue<int> Waiting = new Queue<int>();
        public Queue<Thing> Line = new Queue<Thing>();
        public Stack<Thing> Pile = new Stack<Thing>();
        public int[,] Map = new int[1, 1];
        public Thing[,,] Cube = null;
        public Pouch Pouch = default;
        public Mood Feels = new Angry();
        public Action Done;
        public int HeldChanges;
        public Thing HeldWas, HeldNow;

        [GApi.OnChanged(nameof(Held)), GApi.Local]
        void HeldChanged(Thing was, Thing now)
        {
            HeldChanges++;
            HeldWas = was;
            HeldNow = now;
        }

        public int ViewCalls;
        public int PredictedHits;
        public int VerifiedHits;
        public int LastValue;
        public string LastLabel;
        public char LastMark;
        public int ShownLine;
        public int ShownArg;

        [GApi.View]
        void Render() => ViewCalls++;

        [GApi.On<PingEvent>, GApi.Local]
        void OnPingPredicted(PingEvent e)
        {
            PredictedHits++;
            LastValue = e.Value;
            LastLabel = e.Label;
            LastMark = e.Mark;
        }

        [GApi.On<PingEvent>, GApi.Local, GApi.Verified]
        void OnPingVerified(PingEvent e)
        {
            VerifiedHits++;
            LastValue = e.Value;
        }

        public bool PurrPlay(int line, ref GApi.ShownValues values)
        {
            if (line != 88)
                return false;
            ShownLine = line;
            ShownArg = values.Int(0);
            return true;
        }
    }

    // A class with lines that follow its fields: they run before its views, and all of them for another entity
    sealed class TestKept : GApi.SimulatedIdentity, GApi.IShownKept
    {
        public readonly List<string> Said = new List<string>();

        void GApi.IShownKept.PurrShow(bool first) => Said.Add(first ? "all" : "changed");

        [GApi.View]
        void Render() => Said.Add("view");
    }

    sealed class TestBody : GApi.SimulatedRigidBody3D
    {
        public TestBody Link { get; set; }
        public float Speed { get; set; }
        public int Value { get; set; }
        public List<int> Marks = new List<int>();
        public Grip[] Grips = Array.Empty<Grip>();
        public List<godotstubs::Godot.Vector3> Spots { get => spots; set { spots = value; SpotsSet++; } }
        public int SpotsSet;
        List<godotstubs::Godot.Vector3> spots;
    }

    enum Grip : byte { Loose, Firm = 200 }

    sealed class TestListener : GApi.SimulatedComponent
    {
        public int Heard;
        [GApi.On<PingEvent>, GApi.Local]
        void Hear([GApi.Verified] PingEvent e) => Heard += e.Value;
    }

    static class Views
    {
        public static int Frames;
        public static TestBody Last;
        public static int Calls;
        [GApi.View] static void Frame() => Frames++;
        public static int FirstFrame;
        [GApi.View, GApi.WithoutOwnership] static void Show(TestBody body)
        {
            if (Calls == 0) FirstFrame = Frames;
            Last = body;
            Calls++;
        }
    }

    // A class with static [ViewCall]s, as the generator writes its part: `Purr__Called` plays the numbers it has
    static class Called
    {
        public static int Line, Amount, Plays;
        public static long Blow;
        public static string Words;
        public static char Mark, Past;

        internal static bool Purr__Called(int line, ref GApi.ShownValues values)
        {
            if (line == 93)
            {
                Words = values.Text(0) + "|" + values.Text(1);
                return true;
            }
            if (line == 94)
            {
                Mark = values.Char(0);
                Past = values.Char(1);
                return true;
            }
            if (line != 91) return false;
            Line = line;
            Amount = values.Int(0);
            Blow = values.Whole(1);
            Plays++;
            return true;
        }
    }

    // What the match keeps in the game's own classes, and in .NET's queues, stacks and grids: made here once with none of
    // the game's code run, and filled where it is from then on
    static void ObjectProblems(GApi.PurrGlobals batch, Action<bool, string> check)
    {
        static GodotCollections.Dictionary thing(int id) => new GodotCollections.Dictionary { ["Id"] = id, ["Marks"] = id + 1, ["Notes"] = new[] { id, id } };
        static GodotCollections.Array things(params int[] ids)
        {
            var made = new GodotCollections.Array();
            foreach (int id in ids) made.Add(thing(id));
            return made;
        }

        static string ids(IEnumerable<Thing> of) => string.Join(",", System.Linq.Enumerable.Select(of, one => one.Id));

        var tree = new godotstubs::Godot.SceneTree();
        var runner = new Runner { Name = "Purr" };
        tree.Root.AddChild(runner);
        var previous = godotstubs::Godot.Engine.StandInMainLoop;
        godotstubs::Godot.Engine.StandInMainLoop = tree;
        try
        {
            GApi.PurrGlobals.LoseTypes();
            var holder = new TestActor();
            batch.RegisterSlot(5, holder, 105, 7, null, null);
            void shown(string field, godotstubs::Godot.Variant value) => batch.ApplyFields(new GodotCollections.Array { 5, "TestActor", field, value });
            int made = Thing.Made, errors = godotstubs::Godot.GD.PushedErrors.Count;

            var own = holder.Held;
            shown("Held", thing(5));
            var held = holder.Held;
            check(!ReferenceEquals(own, held) && own.Id == 1, "an object of the game's own must be left as it is");
            check(held.Id == 5 && held.Marks == 6 && string.Join(",", held.Notes) == "5,5", "an object must have the match's values, a property that can only be read among them");
            shown("Held", thing(6));
            check(ReferenceEquals(held, holder.Held) && held.Id == 6, "an object must be filled where it is");

            shown("Things", things(1, 2));
            var (first, second) = (holder.Things[0], holder.Things[1]);
            shown("Things", things(3, 4, 5));
            check(ids(holder.Things) == "3,4,5" && ReferenceEquals(first, holder.Things[0]) && ReferenceEquals(second, holder.Things[1]), "a list's objects must be filled where they are");
            shown("Named", new GodotCollections.Dictionary { ["7"] = thing(7) });
            var named = holder.Named["7"];
            shown("Named", new GodotCollections.Dictionary { ["6"] = thing(6), ["7"] = thing(8) });
            check(holder.Named.Count == 2 && holder.Named["6"].Id == 6 && ReferenceEquals(named, holder.Named["7"]) && named.Id == 8, "a dictionary's objects must be filled under their keys");
            shown("Pouch", new GodotCollections.Dictionary { ["Count"] = 2, ["Thing"] = thing(9) });
            var inside = holder.Pouch.Thing;
            shown("Pouch", new GodotCollections.Dictionary { ["Count"] = 3, ["Thing"] = thing(10) });
            check(holder.Pouch.Count == 3 && ReferenceEquals(inside, holder.Pouch.Thing) && inside.Id == 10, "a struct's object must be filled where it is");

            var waiting = holder.Waiting;
            shown("Waiting", new GodotCollections.Dictionary { ["items"] = new[] { 1, 2, 3 }, ["head"] = 1 });
            check(ReferenceEquals(waiting, holder.Waiting) && string.Join(",", waiting) == "2,3", $"a queue must have what isn't taken yet: {string.Join(",", waiting)}");
            shown("Line", new GodotCollections.Dictionary { ["items"] = things(1, 2, 3), ["head"] = 1 });
            var next = holder.Line.Peek();
            shown("Line", new GodotCollections.Dictionary { ["items"] = things(4, 5), ["head"] = 0 });
            check(ids(holder.Line) == "4,5" && next.Id == 4, $"a queue's objects: {ids(holder.Line)}");
            shown("Pile", new GodotCollections.Dictionary { ["items"] = things(1, 2) });
            var bottom = System.Linq.Enumerable.Last(holder.Pile);
            shown("Pile", new GodotCollections.Dictionary { ["items"] = things(3, 4, 5) });
            check(ids(holder.Pile) == "5,4,3" && bottom.Id == 3, $"a stack must have its last on top: {ids(holder.Pile)}");

            shown("Map", new GodotCollections.Dictionary { ["items"] = new[] { 1, 2, 3, 4, 5, 6 }, ["length0"] = 2, ["length1"] = 3 });
            var map = holder.Map;
            check(map.GetLength(0) == 2 && map.GetLength(1) == 3 && map[0, 2] == 3 && map[1, 0] == 4, "a grid must have the match's rows");
            shown("Map", new GodotCollections.Dictionary { ["items"] = new[] { 6, 5, 4, 3, 2, 1 }, ["length0"] = 2, ["length1"] = 3 });
            check(ReferenceEquals(map, holder.Map) && map[1, 2] == 1, "a grid as large as it was must be filled where it is");
            shown("Map", new GodotCollections.Dictionary { ["items"] = new[] { 9 }, ["length0"] = 1, ["length1"] = 1 });
            check(holder.Map.Length == 1 && holder.Map[0, 0] == 9 && map[1, 2] == 1, "one of another size must be another grid");
            shown("Cube", new GodotCollections.Dictionary { ["items"] = things(1, 2, 3, 4), ["length0"] = 2, ["length1"] = 1, ["length2"] = 2 });
            check(holder.Cube.GetLength(2) == 2 && holder.Cube[1, 0, 0].Id == 3 && holder.Cube[1, 0, 1].Id == 4, "a grid of three sides must have the match's rows");

            // One of a family, by the number the match keeps with it
            shown("Feels", new GodotCollections.Dictionary { ["kind1"] = 2, ["Since"] = 9, ["hidden"] = 4, ["Level"] = 7, ["With"] = thing(3), ["Done"] = new GodotCollections.Dictionary() });
            var angry = holder.Feels as Angry;
            check(angry != null && angry.Since == 9 && angry.Hidden == 4 && angry.Level == 7 && angry.With.Id == 3 && angry.Done == null,
                "one of a family must be of the class the match says, with what its base class keeps to itself");
            shown("Feels", new GodotCollections.Dictionary { ["kind1"] = 2, ["Since"] = 10, ["hidden"] = 5, ["Level"] = 8, ["With"] = thing(4) });
            check(ReferenceEquals(angry, holder.Feels) && angry.Level == 8 && angry.With.Id == 4, "...and be filled where it is while the class is the same");
            shown("Feels", new GodotCollections.Dictionary { ["kind1"] = 1, ["Since"] = 11, ["hidden"] = 6, ["Level"] = 0 });
            check(holder.Feels is Calm { Since: 11, Hidden: 6 } && angry.Level == 8, "...and another object of another class");
            shown("Feels", new GodotCollections.Dictionary { ["kind1"] = 0, ["Since"] = 0 });
            check(holder.Feels == null, "...and null where the match has none");
            int asked = runner.Asked;
            shown("Feels", new GodotCollections.Dictionary { ["kind1"] = 1, ["Since"] = 1 });
            check(holder.Feels is Calm && runner.Asked == asked && asked <= 2, $"the runner must be asked for the families once a class: {asked}");

            // Which method a field holds only the match knows: plain code's own stays
            Action done = () => { };
            holder.Done = done;
            shown("Done", new GodotCollections.Dictionary { ["which"] = 1 });
            check(holder.Done == done, "a field that holds a method must keep plain code's own");
            check(Thing.Made == made && godotstubs::Godot.GD.PushedErrors.Count == errors, "nothing of the game's code may run, and nothing be said");
        }
        finally
        {
            godotstubs::Godot.Engine.StandInMainLoop = previous;
            GApi.PurrGlobals.LoseTypes();
        }
    }

    public static List<string> Problems()
    {
        var problems = new List<string>();
        void Check(bool ok, string msg)
        {
            if (!ok) problems.Add(msg);
        }

        var clues = GApi.Match.FindAll<Clue>();
        Check(clues.CopyTo(Array.Empty<int>(), c => c.Digit) == 0, "No runner should mean no rows");
        clues.Read(rows => Check(rows.IsEmpty, "Expected empty rows before the match"));

        // Lines that follow fields
        var follows = new TestKept();
        follows._PurrDispatchViews();
        follows._PurrSetEntity(301L, 7L, true, 0L, true);
        follows._PurrDispatchViews();
        follows._PurrDispatchViews();
        follows._PurrSetEntity(302L, 7L, true, 0L, true);
        follows._PurrDispatchViews();
        Check(string.Join(" ", follows.Said) == "view all view changed view all view", $"Lines that follow fields ran as: {string.Join(" ", follows.Said)}");

        Views.Frames = Views.Calls = 0;
        var actor = new TestActor();
        actor._PurrSetEntity(101L, 7L, true, 2L, true);
        Check(actor.Alive && actor.Entity.birth == 101UL && actor.Entity.lineage == 7UL, "_PurrSetEntity did not set Entity/Alive");
        Check(actor.OwnerId.Id == 2UL && actor.IsOwner, "_PurrSetEntity did not set OwnerId/IsOwner");

        // [View] dispatch
        actor._PurrDispatchViews();
        actor._PurrDispatchViews();
        Check(actor.ViewCalls == 2, $"expected 2 [View] calls, got {actor.ViewCalls}");

        // Entity Subscribe<T> (predicted and verified) + [On<T>, Local] + [Verified]
        int subPred = 0, subVer = 0;
        Action<PingEvent> predSub = e => subPred += e.Value;
        Action<PingEvent> verSub = e => subVer += e.Value;
        actor.Subscribe(predSub, verified: false);
        actor.Subscribe(verSub, verified: true);

        var fields = new GodotCollections.Dictionary();
        fields["Value"] = 17;
        fields["Label"] = "hello";
        fields["Mark"] = 0x1F600L; // A letter's code, past what a C# char holds
        actor._PurrDispatchEvent("PingEvent", fields, predicted: true, verified: false);
        Check(actor.PredictedHits == 1 && actor.VerifiedHits == 0, $"predicted dispatch mismatch: pred={actor.PredictedHits}, ver={actor.VerifiedHits}");
        Check(actor.LastValue == 17 && actor.LastLabel == "hello", $"hydrated fields mismatch: {actor.LastValue}, {actor.LastLabel}");
        Check(actor.LastMark == '\uFFFD', $"a character past C#'s own must be '\\uFFFD', got {(int)actor.LastMark:x4}");
        Check(subPred == 17 && subVer == 0, $"entity Subscribe predicted mismatch: subPred={subPred}, subVer={subVer}");

        actor._PurrDispatchEvent("Game.PingEvent", fields, predicted: false, verified: true);
        Check(actor.PredictedHits == 1 && actor.VerifiedHits == 1, $"verified dispatch mismatch: pred={actor.PredictedHits}, ver={actor.VerifiedHits}");
        Check(subPred == 17 && subVer == 17, $"entity Subscribe verified mismatch: subPred={subPred}, subVer={subVer}");

        var tree = new godotstubs::Godot.SceneTree();
        var previous = godotstubs::Godot.Engine.StandInMainLoop;
        godotstubs::Godot.Engine.StandInMainLoop = tree;
        try
        {
            var other = new TestActor();
            var listener = new TestListener();
            tree.Root.AddChild(actor);
            tree.Root.AddChild(other);
            other.AddChild(listener);
            other._PurrSetEntity(102, 7, true, 1, false);
            listener._PurrSetEntity(102, 7, true, 1, false);
            other._PurrSetEntity(102, 7, true, 2, true);
            GApi.PurrGlobals.DispatchGlobalEvent("Game.PingEvent", fields, predicted: true, verified: false);
            Check(actor.PredictedHits == 2 && other.PredictedHits == 1 && listener.Heard == 0,
                "A broadcast must reach each live predicted listener once");
            actor._PurrSetEntity(0, 0, false, 0, false);
            GApi.PurrGlobals.DispatchGlobalEvent("Game.PingEvent", fields, predicted: false, verified: true);
            Check(actor.VerifiedHits == 1 && other.VerifiedHits == 1 && listener.Heard == 17,
                "A confirmed broadcast must skip unbound nodes and reach live components");
            Check(subPred == 17 && subVer == 17, "A broadcast reached an entity subscription");
        }
        finally { godotstubs::Godot.Engine.StandInMainLoop = previous; }
        actor.Unsubscribe(predSub, verified: false);
        actor.Unsubscribe(verSub, verified: true);

        // Global PurrEvents.Subscribe<T>, as the runner asks the game's C# with no node (PurrGlobals, csharp/PurrCSharpGlobals.cs)
        int globalPred = 0, globalVer = 0;
        Action<GlobalRoundEvent> gPred = e => globalPred += e.Round;
        Action<GlobalRoundEvent> gVer = e => globalVer += e.Round;
        GApi.PurrEvents.Subscribe(gPred, verified: false);
        GApi.PurrEvents.Subscribe(gVer, verified: true);
        var gFields = new GodotCollections.Dictionary();
        gFields["Round"] = 5;
        GApi.PurrGlobals.DispatchGlobalEvent("GlobalRoundEvent", gFields, predicted: true, verified: false);
        GApi.PurrGlobals.DispatchGlobalEvent("GlobalRoundEvent", gFields, predicted: false, verified: true);
        Check(globalPred == 5 && globalVer == 5, $"global Subscribe mismatch: pred={globalPred}, ver={globalVer}");
        GApi.PurrEvents.Unsubscribe(gPred, verified: false);
        GApi.PurrEvents.Unsubscribe(gVer, verified: true);

        // Shown-once View(() => ...) dispatch
        var shownArgs = new GodotCollections.Array { 42 };
        bool shownPlayed = actor._PurrPlayOnce(88, shownArgs);
        Check(shownPlayed && actor.ShownLine == 88 && actor.ShownArg == 42, $"_PurrPlayOnce mismatch: played={shownPlayed}, line={actor.ShownLine}, arg={actor.ShownArg}");
        // ...and a line its class hasn't is said not played, which the runner makes an error of
        Check(!actor._PurrPlayOnce(89, shownArgs), "_PurrPlayOnce said it played a line the class hasn't");

        // A static [ViewCall]: its made event names no entity, and the class that has its number plays it
        Called.Line = Called.Amount = Called.Plays = 0;
        var called = new GodotCollections.Dictionary();
        called["line"] = 91;
        called["args"] = new GodotCollections.Array { 6, 1 };
        GApi.PurrGlobals.DispatchGlobalEvent("PurrShown_Game_int_Blow", called, predicted: true, verified: false);
        GApi.PurrGlobals.DispatchGlobalEvent("PurrShownVerified_Game_int_Blow", called, predicted: false, verified: true);
        Check(Called.Plays == 2 && Called.Line == 91 && Called.Amount == 6 && Called.Blow == 1, $"static [ViewCall] dispatch mismatch: plays={Called.Plays}, line={Called.Line}, amount={Called.Amount}, blow={Called.Blow}");
        called["line"] = 92;
        int pushedBefore = godotstubs::Godot.GD.PushedErrors.Count;
        GApi.PurrGlobals.DispatchGlobalEvent("PurrShown_Game_int_Blow", called, predicted: true, verified: false);
        GApi.PurrGlobals.DispatchGlobalEvent("PurrShown_Game_int_Blow", called, predicted: true, verified: false);
        Check(Called.Plays == 2, "a static [ViewCall] number no class has was played");
        // ...and is an error that says what to do, once
        var pushed = godotstubs::Godot.GD.PushedErrors;
        Check(pushed.Count == pushedBefore + 1 && pushed[pushed.Count - 1].Contains("number 92") && pushed[pushed.Count - 1].Contains("Build the solution"),
            $"a static [ViewCall] number no class has: expected one error naming it and the fix, got {pushed.Count - pushedBefore}");
        // ...and text, as the runner hands a made event's
        called["line"] = 93;
        called["args"] = new GodotCollections.Array { "well met", "" };
        GApi.PurrGlobals.DispatchGlobalEvent("PurrShown_Game_string_string", called, predicted: true, verified: false);
        Check(Called.Words == "well met|", $"a static [ViewCall]'s text mismatch: `{Called.Words}`");

        // ...and characters, each its letter's code
        called["line"] = 94;
        called["args"] = new GodotCollections.Array { (long)'k', 0x1F600L };
        GApi.PurrGlobals.DispatchGlobalEvent("PurrShown_Game_char_char", called, predicted: true, verified: false);
        Check(Called.Mark == 'k' && Called.Past == '\uFFFD', $"a static [ViewCall]'s characters mismatch: {(int)Called.Mark:x4}, {(int)Called.Past:x4}");

        // Physics body Subscribe/Unsubscribe + child hierarchy
        var root = new GodotNode();
        var body = new TestBody();
        body._PurrSetEntity(202L, 9L, true, 1L, false);
        Check(Views.Calls == 0, "a static body view ran for a different script");
        body._PurrDispatchViews(false);
        Check(Views.Frames == 2 && Views.Calls == 1 && Views.Last == body, "static [View] must select its body once");
        body._PurrSetEntity(202L, 9L, true, 1L, true);
        body._PurrDispatchViews(false);
        Check(Views.Calls == 1, "static [View] ignored ownership");
        int bodySub = 0;
        Action<PingEvent> bSub = e => bodySub += e.Value;
        body.Subscribe(bSub);
        body._PurrDispatchEvent("PingEvent", fields, predicted: true, verified: false);
        Check(bodySub == 17, $"SimulatedRigidBody3D Subscribe mismatch: {bodySub}");
        body.Unsubscribe(bSub);
        root.AddChild(actor);
        actor.AddChild(body);
        Check(root.GetChildCount() == 1 && ReferenceEquals(root.GetChild(0), actor), "Node child list mismatch");
        Check(actor.GetChildCount() == 1 && ReferenceEquals(actor.GetChild(0), body), "Nested Node child list mismatch");

        // Batched dispatch must keep slot and method order after a low slot is reused.
        var batch = new GApi.PurrGlobals();
        var high = new TestBody();
        var low = new TestBody();
        batch.RegisterSlot(8, high, 108, 7, null, null);
        batch.RegisterSlot(2, low, 102, 7, null, null);
        var link = new GodotCollections.Dictionary { ["birth"] = 102L, ["lineage"] = 7L };
        var changes = new GodotCollections.Array { 8, "TestBody", "Value", 123, 8, "TestBody", "Link", link };
        batch.ApplyFields(changes);
        Check(high.Value == 123 && high.Link == low, "batched field and node reference writes");
        batch.BindFields(new GodotCollections.Array { "TestBody", "Value", "TestBody", "Speed", "TestBody", "Link" });
        high.Link = null;
        batch.ApplyFields(new GodotCollections.Array
        {
            new[] { 8, 0, 1, 21, 8, 2, 0, 1, 8, 1, 2, BitConverter.SingleToInt32Bits(-1.25f), 8, 0, 1, -9 },
            link
        });
        Check(high.Value == -9 && high.Speed == -1.25f && high.Link == low, "packed scalar and reference write order");
        batch.BindFields(new GodotCollections.Array { "TestBody", "Speed" });
        batch.ApplyFields(new GodotCollections.Array { new[] { 8, 0, 2, BitConverter.SingleToInt32Bits(7.5f) } });
        Check(high.Speed == 7.5f && high.Value == -9, "a changed field selection must replace the old indices");
        batch.BindFields(new GodotCollections.Array { "TestBody", "Marks", "TestBody", "Grips", "TestBody", "Spots", "TestBody", "Value" });
        int one = BitConverter.SingleToInt32Bits(1f);
        var lists = new GodotCollections.Array
        {
            new[] { 8, 0, 3, 5, 2, 12, 4, 5, 6, 8, 1, 3, 4, 4, 5, 200 << 8 | 200 << 24, 200, 8, 2, 3, 5, 7, 12, one, 0, one, 8, 3, 1, 77 }
        };
        batch.ApplyFields(lists);
        Check(string.Join(",", high.Marks) == "4,5,6", "a list from the match's bytes");
        Check(string.Join(",", high.Grips) == "Loose,Firm,Loose,Firm,Firm", "an array of a byte's enum from the match's bytes");
        Check(high.Spots != null && high.Spots.Count == 1 && high.Spots[0].X == 1f && high.Spots[0].Y == 0f && high.Spots[0].Z == 1f, "a property's list from the match's bytes");
        Check(high.Value == 77, "the record after a list");
        var marks = high.Marks;
        batch.ApplyFields(lists);
        Check(ReferenceEquals(marks, high.Marks), "a list the node holds already must be left alone");
        Check(high.SpotsSet == 2, "a property's own code must run at each change of its row");
        marks[1] = 9;
        batch.ApplyFields(lists);
        Check(string.Join(",", high.Marks) == "4,5,6" && marks[1] == 9, "a list this machine changed must be put right, in one of its own");
        ObjectProblems(batch, Check);
        var holder = new TestActor();
        var thing = new GodotCollections.Dictionary { ["Id"] = 5 };
        holder._PurrSetEntity(105, 7, true, 1, false);
        holder._PurrDispatchEvent("Changed<TestActor.Held>", new GodotCollections.Dictionary { ["old"] = thing, ["value"] = thing }, predicted: true, verified: false);
        Check(holder.HeldChanges == 1 && holder.HeldWas?.Id == 5 && holder.HeldNow?.Id == 5, $"a changed class's handler must be called once, with what it was and is: {holder.HeldChanges}");
        var deck = new godotstubs::Godot.CollisionShape3D();
        var hull = new godotstubs::Godot.CollisionPolygon2D();
        batch.RegisterSlot(3, deck, 103, 7, null, null);
        batch.RegisterSlot(4, hull, 104, 7, null, null);
        batch.BindFields(new GodotCollections.Array { "Godot.CollisionShape", "disabled" });
        batch.ApplyFields(new GodotCollections.Array { new[] { 3, 0, 1, 1, 4, 0, 1, 1 } });
        Check(deck.Disabled && hull.Disabled, "a collision shape with no script shows the match's disabled");
        batch.ApplyFields(new GodotCollections.Array { 3, "Godot.CollisionShape", "disabled", false });
        Check(!deck.Disabled && hull.Disabled, "...and again when it's on");
        deck.Shape = new godotstubs::Godot.CapsuleShape3D();
        batch.ApplyFields(new GodotCollections.Array { 3, "Godot.CollisionShape", "radius", 0.25f, 3, "Godot.CollisionShape", "height", 1f,
            3, "Godot.CollisionShape", "position", new godotstubs::Godot.Vector3(0f, -0.5f, 0f), 3, "Godot.CollisionShape", "size", new godotstubs::Godot.Vector3(1f, 1f, 1f) });
        Check(deck.Shape is godotstubs::Godot.CapsuleShape3D { Radius: 0.25f, Height: 1f } && deck.Position.Y == -0.5f, "...with its place and its Shape's sizes");
        Views.Frames = Views.Calls = 0;
        batch.DispatchAllViews();
        Check(Views.Frames == 1 && Views.FirstFrame == 1 && Views.Calls == 2 && Views.Last == high,
            "batched parameterless and per-entity views ran out of order");
        batch.UnregisterSlot(2);
        batch.ApplyFields(changes);
        Check(high.Link == low, "departing nodes must resolve through their last frame");
        batch.ClearLeaving();
        batch.ApplyFields(changes);
        Check(high.Link == null, "departed node was still visible");
        batch.RegisterSlot(2, low, 202, 7, null, null);
        batch.DispatchAllViews();
        batch.UnregisterSlot(8);
        batch.DispatchAllViews();
        Check(Views.Frames == 3 && Views.Calls == 5 && Views.Last == low, "batch retained the wrong slot after reuse");
        batch.ClearSlots();
        batch.DispatchAllViews();
        Check(Views.Frames == 3 && Views.Calls == 5, "cleared batch still ran a view");

        problems.AddRange(GodotPlainReadsTest.Problems());
        return problems;
    }
}
