// Unity's side of a simulated class's [View] and [On<T>, Local] methods, and plain-C# event subscriptions
// (PurrEvents.Subscribe<T> and SimulatedIdentity.Subscribe<T>): plain C# on this machine, which the lowering
// writes no Purr for. The post-processor writes a call of each [View]/[On<T>, Local] into
// the class and says it to IdentityWeave as the assembly loads (PurrNet.Cheetah.Identity.Views.cs); this is
// what calls them and dispatches subscribed events.
//
//  - An [On<T>, Local] is called as this machine hears its event: for the predicted hearing, which the engine gives once
//    whatever the rollbacks, or with [Verified] once the server confirmed the tick. An event sent to an entity is
//    heard by the object of the class on the GameObject showing it (an entity gone by the frame that hears its event,
//    a death, Destroyed or Hidden, is heard before its GameObject is let go); one sent to the world, by every object
//    of the class that shows an entity. What was heard is read from the frame's packet once, and handed to each.
//  - Plain-C# subscriptions (PurrEvents.Subscribe<T> for world/global/any-event, identity.Subscribe<T> for one
//    entity) drive PurrRunner's purr_embed_view_want dynamically via HearingVersion/MarkHeard so zero event data is
//    serialized when no subscriber is registered, and dispatch without per-frame allocations.
//  - A [View] is called at the end of every frame, for each object of its class that shows an entity and is on
//    (its GameObject active and the script enabled, as Unity's Update), after the frame's fields are stored and the
//    frame's events heard; then each static [View]. Plain views go by pass and by what they come after, with the
//    native passes between them (Order, PurrRunner.ViewPass).
//
// A frame costs what is called: a game with no such method or subscription tests one count, and a frame that hears
// none of their events looks at no record twice. A dedicated server's build calls none (PurrShown.Plays).

using System;
using System.Collections.Generic;

namespace PurrNet.Cheetah.Unity
{
    internal static unsafe class PurrViews
    {
        // A [View] in the running game: the classes whose objects run it (its own and those under it the frame lists)
        sealed class Viewing
        {
            internal IdentityViewing Said;
            internal IdentityClass[] Classes;
        }

        // An [On<T>, Local] in the running game: its event's bytes, and the classes whose objects hear it
        sealed class Hearing
        {
            internal IdentityHearing Said;
            internal uint Size;
            internal IdentityClass[] Classes;
            internal bool[] Runs; // By a class's IdentityClass.Index: whether it is one of `Classes`
            internal bool Gone; // That one confirmed after its entity's GameObject was let go heard nowhere: once a game

            // The object that hears an event sent to an entity, of the simulated classes on its GameObject: the first
            // of the method's class or one under it, known by the class the frame lists it in; null for none
            internal SimulatedIdentity On(SimulatedIdentity[] beside)
            {
                for (var b = 0; b < beside.Length; b++)
                {
                    var on = beside[b];
                    if (ReferenceEquals(on, null) || on.lost) continue;
                    var c = on.listed;
                    if (c != null && c.Index < Runs.Length ? Runs[c.Index] : Said.Class.IsInstanceOfType(on)) return on;
                }
                return null;
            }
        }

        // An event's active plain-C# subscription channels, resolved against the running game's schema: null for none, and
        // more than one where some subscribe to its struct and some to its class (PurrEvent)
        struct Subscribed
        {
            internal IdentityEventChannel[] Channels;
            internal uint Size;

            internal bool HasGlobal(bool verified)
            {
                for (var i = 0; Channels != null && i < Channels.Length; i++)
                    if (Channels[i].HasGlobal(verified)) return true;
                return false;
            }

            internal bool HasEntity(bool verified)
            {
                for (var i = 0; Channels != null && i < Channels.Length; i++)
                    if (Channels[i].HasEntity(verified)) return true;
                return false;
            }
        }

        // Of the event a channel reads (IdentityEventChannel.Read): what isn't in its bytes
        internal static PurrEventInfo HeardAs;

        const byte FlagWorld = 1;
        const byte FlagEntityStay = 2;
        const byte FlagGlobal = 4;

        // One plain view in the frame's order: a class's (its objects') or a static one, in its pass
        struct Step
        {
            internal int Pass;
            internal Viewing Class;
            internal IdentityStaticViewing Static;
        }

        static PurrRunner running;
        static Viewing[] viewings = Array.Empty<Viewing>();
        static IdentityStaticViewing[] staticViews = Array.Empty<IdentityStaticViewing>(); // Called once a frame, after the objects'
        // Every plain view, by pass and then as each comes after others, and how many passes the frame has: the plain
        // passes and the native ones between them
        static Step[] steps = Array.Empty<Step>();
        static int passes;
        static int nativePasses;
        static Hearing[][] byType = Array.Empty<Hearing[]>(); // By the schema's type: what hears that event, null for none
        static Subscribed[] subscribedByType = Array.Empty<Subscribed>(); // By the schema's type: active PurrEvents/identity subscriptions
        static int[] subscribedTypes = Array.Empty<int>();                // Active schema type indices in subscribedByType
        static int subscribedCount;
        static int subscribedVersion = -1;
        static bool verified; // A method here waits for the server to confirm what it hears
        // By the frame's heard record: the GameObject of the entity it was sent to, which hears it at the frame's end,
        // and flags for world/staying-entity/global dispatch. Found once a frame, before the gone are let go.
        static PurrEntity[] heardBy = Array.Empty<PurrEntity>();
        static byte[] dispatchFlags = Array.Empty<byte>();
        static int heardCount;
        static readonly List<IdentityClass> found = new List<IdentityClass>();

        // The tests: [On<T>, Local] calls made, [View] calls, and static [View] calls
        internal static int Heard, Viewed, StaticViewed;

        // Play starts (with domain reload disabled, nothing from the last Play stays subscribed)
        internal static void Reset()
        {
            IdentityEvents.ResetAll();
            IdentityEvents.OnException = LogException;
            Stopped();
        }

        static void LogException(Exception thrown, object context)
        {
            global::UnityEngine.Debug.LogException(thrown, context as global::UnityEngine.Object);
        }

        // The game ended, or a Play starts
        internal static void Stopped()
        {
            running = null;
            viewings = Array.Empty<Viewing>();
            staticViews = Array.Empty<IdentityStaticViewing>();
            steps = Array.Empty<Step>();
            passes = nativePasses = 0;
            byType = Array.Empty<Hearing[]>();
            verified = false;
            ClearSubscribedTable();
            subscribedVersion = -1;
            IdentityEvents.ClearAllEntities();
            Array.Clear(heardBy, 0, heardBy.Length);
            Array.Clear(dispatchFlags, 0, dispatchFlags.Length);
            heardCount = 0;
            Heard = Viewed = StaticViewed = 0;
        }

        // The plain views in the frame's order: by pass, and in a pass each after the ones it comes after (its [After]s
        // and the others' [Before]s), else as said (a class's before the static ones). Found once a game.
        static void Order()
        {
            var all = new List<(Step Step, string Name, string[] After)>();
            foreach (var viewing in viewings)
                all.Add((new Step { Pass = viewing.Said.Pass, Class = viewing }, viewing.Said.Class.FullName + "." + viewing.Said.Method, viewing.Said.After));
            foreach (var said in staticViews)
                all.Add((new Step { Pass = said.Pass, Static = said }, said.Class.FullName + "." + said.Method, said.After));
            var most = -1;
            foreach (var one in all)
                if (one.Step.Pass > most) most = one.Step.Pass;
            nativePasses = IdentityWeave.NativePasses;
            // Plain pass n runs before native pass n + 1, the last plain pass after the last native one
            passes = System.Math.Max(most + 1, nativePasses + 1);
            var ordered = new List<Step>(all.Count);
            var placed = new bool[all.Count];
            for (var pass = 0; pass <= most; pass++)
            {
                // Each time round, the first not placed whose views before it in its pass are: the lowering refused a loop
                // (PCS0519), and one across assemblies that closes one is run as said
                for (var left = all.Count; left > 0; left--)
                {
                    var next = -1;
                    for (var i = 0; i < all.Count && next < 0; i++)
                    {
                        if (placed[i] || all[i].Step.Pass != pass) continue;
                        var ready = true;
                        foreach (var before in all[i].After)
                        {
                            for (var j = 0; j < all.Count && ready; j++)
                                if (!placed[j] && j != i && all[j].Step.Pass == pass && all[j].Name == before) ready = false;
                        }
                        if (ready) next = i;
                    }
                    if (next < 0)
                    {
                        for (var i = 0; i < all.Count && next < 0; i++)
                            if (!placed[i] && all[i].Step.Pass == pass) next = i;
                    }
                    if (next < 0) break;
                    placed[next] = true;
                    ordered.Add(all[next].Step);
                }
            }
            steps = ordered.ToArray();
        }

        static void ClearSubscribedTable()
        {
            for (var i = 0; i < subscribedCount; i++)
            {
                var t = subscribedTypes[i];
                if ((uint)t < (uint)subscribedByType.Length) subscribedByType[t] = default;
            }
            subscribedCount = 0;
        }

        // What PurrRunner.SendReads checks once a frame (one int compare) to know whether plain-C# subscriptions changed
        internal static int HearingVersion() => IdentityEvents.Version;

        // Whether anything in the game's C# waits for the server to confirm an event (PurrRunner.SayVerified)
        internal static bool HearsVerified() => verified || IdentityEvents.Verified || PurrShown.Verified;

        // Marks each schema event type that currently has an active plain-C# subscription in PurrRunner's view-want bitset
        internal static void MarkHeard(PurrRunner runner, ulong[] bits)
        {
            if (runner != running || !PurrShown.Plays) return;
            if (IdentityEvents.Version != subscribedVersion) SyncSubscriptions(runner);
            for (var i = 0; i < subscribedCount; i++) runner.MarkRead(bits, subscribedTypes[i]);
        }

        // Resolves every active IdentityEventChannel against the running game's schema. Only runs when an event type
        // gains its first subscriber or loses its last (or when the schema binds anew).
        static void SyncSubscriptions(PurrRunner runner)
        {
            ClearSubscribedTable();
            subscribedVersion = IdentityEvents.Version;
            if (!PurrShown.Plays || IdentityEvents.ActiveCount == 0) return;
            var host = IdentityHost.Current;
            var schema = runner.schema;
            if (host == null || schema == null) return;
            var total = schema.types.Length;
            if (subscribedByType.Length < total) subscribedByType = new Subscribed[total];
            var channels = IdentityEvents.Channels;
            for (var i = 0; i < channels.Count; i++)
            {
                var channel = channels[i];
                if (!channel.HasAny) continue;
                var type = channel.Find(host, out var size);
                if (type < 0 || type >= total) continue;
                var had = subscribedByType[type].Channels;
                if (had != null)
                {
                    Array.Resize(ref had, had.Length + 1);
                    had[had.Length - 1] = channel;
                    subscribedByType[type].Channels = had;
                    continue;
                }
                subscribedByType[type] = new Subscribed { Channels = new[] { channel }, Size = size };
                if (subscribedCount == subscribedTypes.Length)
                    Array.Resize(ref subscribedTypes, subscribedTypes.Length == 0 ? 8 : subscribedTypes.Length * 2);
                subscribedTypes[subscribedCount++] = type;
            }
        }

        // The running game's classes were found (PurrIdentities.Find): the classes each method runs for, and the
        // events heard, which are asked of the match
        internal static void Found(PurrRunner runner)
        {
            running = runner;
            viewings = Array.Empty<Viewing>();
            staticViews = Array.Empty<IdentityStaticViewing>();
            steps = Array.Empty<Step>();
            passes = nativePasses = 0;
            byType = Array.Empty<Hearing[]>();
            verified = false;
            ClearSubscribedTable();
            subscribedByType = Array.Empty<Subscribed>();
            subscribedVersion = -1;
            heardCount = 0;
            if (!PurrShown.Plays) return;
            IdentityEvents.OnException ??= LogException;
            var host = IdentityHost.Current;
            var schema = runner.schema;
            if (host == null || schema == null) return;
            var views = new List<Viewing>();
            foreach (var said in IdentityWeave.Views)
            {
                var classes = Of(said.Class);
                if (classes.Length > 0) views.Add(new Viewing { Said = said, Classes = classes });
            }
            viewings = views.ToArray();
            staticViews = IdentityWeave.StaticViews.ToArray();
            // One that goes through a simulated class's objects: those of the classes the running game has of it
            foreach (var said in staticViews)
            {
                if (said.Entities is IdentityObjects objects) objects.Classes = Of(said.Over);
            }
            Order();
            foreach (var said in IdentityWeave.Hearings)
            {
                var classes = Of(said.Class);
                if (classes.Length == 0) continue;
                var type = said.Find(host, out var size);
                if (type < 0 || type >= schema.types.Length) continue;
                if (byType.Length == 0) byType = new Hearing[schema.types.Length][];
                var runs = new bool[IdentityWeave.All.Count];
                foreach (var c in classes) runs[c.Index] = true;
                var heard = new Hearing { Said = said, Size = size, Classes = classes, Runs = runs };
                var had = byType[type];
                if (had == null) byType[type] = new[] { heard };
                else
                {
                    Array.Resize(ref had, had.Length + 1);
                    had[had.Length - 1] = heard;
                    byType[type] = had;
                }
                verified |= said.Verified;
                runner.Want(schema.types[type].name);
            }
            SyncSubscriptions(runner);
        }

        // The classes of the running game whose objects run a method of `declared`: its own and those under it, each
        // that the frame goes through (lists its instances)
        static IdentityClass[] Of(Type declared)
        {
            found.Clear();
            foreach (var c in IdentityWeave.All)
            {
                if (c.Watched && declared.IsAssignableFrom(c.Type)) found.Add(c);
            }
            var classes = found.ToArray();
            found.Clear();
            return classes;
        }

        // Before the GameObjects of the entities the frame's packet hasn't are let go: each heard event's object is
        // found, and the ones about to go hear theirs now (including Destroyed, Hidden, and death-tick events)
        internal static void Leaving(PurrRunner runner)
        {
            heardCount = 0;
            if (runner != running || !PurrShown.Plays) return;
            if (IdentityEvents.Version != subscribedVersion) SyncSubscriptions(runner);
            if (byType.Length == 0 && subscribedCount == 0) return;
            // The frame's events as it first heard them, taken again after each method (PurrRunner.HeardPacket): one
            // that has the packet written again leaves them, and their places here, where they were
            var count = runner.HeardPacket.HeardCount;
            if (count == 0) return;
            if (heardBy.Length < count)
            {
                var room = count > heardBy.Length * 2 ? count : heardBy.Length * 2;
                heardBy = new PurrEntity[room];
                dispatchFlags = new byte[room];
            }
            heardCount = count;
            for (var i = 0; i < count; i++)
            {
                heardBy[i] = null;
                dispatchFlags[i] = 0;
                var record = runner.HeardPacket.Heard(i);
                var hearings = record.Type < (uint)byType.Length ? byType[record.Type] : null;
                var wantsHearing = hearings != null && Hears(hearings, record.Verified);
                var sub = record.Type < (uint)subscribedByType.Length ? subscribedByType[record.Type] : default;
                var wantsGlobal = !record.Again && sub.HasGlobal(record.Verified);
                var wantsEntity = sub.HasEntity(record.Verified);
                if (!wantsHearing && !wantsGlobal && !wantsEntity) continue;
                if (wantsGlobal) dispatchFlags[i] |= FlagGlobal;
                if ((record.TargetBirth | record.TargetLineage) == 0)
                {
                    if (wantsHearing) dispatchFlags[i] |= FlagWorld;
                    continue;
                }
                if (!wantsHearing && !wantsEntity) continue;
                var view = runner.ViewFor(record);
                if (ReferenceEquals(view, null))
                {
                    if (runner.HearLater(i, record.TargetBirth, record.TargetLineage)) continue; // Its scene is loading
                    if (record.Verified && wantsHearing) Lost(hearings);
                    continue;
                }
                if (view.Seen)
                {
                    heardBy[i] = view;
                    dispatchFlags[i] |= FlagEntityStay;
                }
                else
                {
                    if (wantsHearing) Hear(runner, hearings, record, view);
                    if (runner != running) return;
                    if (wantsEntity) HearSubscribed(runner, sub, record, view, true, false);
                    if (runner != running) return;
                }
            }
        }

        static bool Hears(Hearing[] hearings, bool verified)
        {
            for (var h = 0; h < hearings.Length; h++)
            {
                if (hearings[h].Said.Verified == verified) return true;
            }
            return false;
        }

        // A confirmed event of an entity no GameObject shows any more: said once a game, for each method that missed one
        static void Lost(Hearing[] hearings)
        {
            for (var h = 0; h < hearings.Length; h++)
            {
                var hearing = hearings[h];
                if (!hearing.Said.Verified || hearing.Gone) continue;
                hearing.Gone = true;
                global::UnityEngine.Debug.LogWarning($"Purr: {hearing.Said.Class.Name}.{hearing.Said.Method} missed a confirmed `{hearing.Said.Event.Name}`, because its entity's GameObject was already gone. Remove [Verified] to hear it right away, or handle it in a class on an object that stays.");
            }
        }

        // At the frame's end: the events of the objects that stay and global subscriptions, in the order they were sent,
        // then every [View]
        internal static void Shown(PurrRunner runner)
        {
            if (runner != running) return;
            var count = heardCount < runner.HeardPacket.HeardCount ? heardCount : runner.HeardPacket.HeardCount;
            heardCount = 0;
            for (var i = 0; i < count; i++)
            {
                var flags = dispatchFlags[i];
                var view = heardBy[i];
                if (flags == 0) continue;
                dispatchFlags[i] = 0;
                heardBy[i] = null;
                var record = runner.HeardPacket.Heard(i);
                // (A method's own code may have ended the game: nothing more is called then)
                if (runner != running) return;
                if ((flags & FlagWorld) != 0)
                {
                    var hearings = record.Type < (uint)byType.Length ? byType[record.Type] : null;
                    if (hearings != null) HearAll(runner, hearings, record);
                }
                else if ((flags & FlagEntityStay) != 0 && !ReferenceEquals(view, null))
                {
                    var hearings = record.Type < (uint)byType.Length ? byType[record.Type] : null;
                    if (hearings != null) Hear(runner, hearings, record, view);
                }
                if (runner != running) return;
                if (IdentityEvents.Version != subscribedVersion) SyncSubscriptions(runner);
                if (record.Type >= (uint)subscribedByType.Length) continue;
                HearSubscribed(runner, subscribedByType[record.Type], record, view, (flags & FlagEntityStay) != 0, (flags & FlagGlobal) != 0);
            }
            // The plain views pass by pass; between two, the native pass the next ones come after, which reads what
            // these wrote of [Local] fields and writes what the next ones read (PurrRunner.ViewPass)
            var at = 0;
            for (var pass = 0; pass < passes && runner == running; pass++)
            {
                for (; at < steps.Length && steps[at].Pass == pass && runner == running; at++)
                {
                    var step = steps[at];
                    if (step.Class != null) Run(step.Class);
                    else Run(step.Static);
                }
                if (pass < nativePasses && runner == running) runner.ViewPass((uint)(pass + 1));
            }
        }

        static void Run(Viewing viewing)
        {
            var call = viewing.Said.Call;
            foreach (var c in viewing.Classes)
            {
                SimulatedIdentity one = null;
                int i = 0, ran = 0;
                // Once, and again from the next object after one whose method threw
                while (i < c.Count)
                {
                    try
                    {
                        // A method's own code may let objects go as it runs: the class's list is read again after each
                        while (i < c.Count)
                        {
                            one = c.Shown[i++];
                            if (ReferenceEquals(one, null) || one.lost || !one.isActiveAndEnabled) continue;
                            ran++;
                            call(one);
                        }
                    }
                    catch (Exception thrown)
                    {
                        global::UnityEngine.Debug.LogException(thrown, one);
                    }
                }
                Viewed += ran;
            }
        }

        // A static [View], once, or through the entities it runs for (what one throws for an entity is said there, and
        // the rest go on: IdentityWeave.Threw)
        static void Run(IdentityStaticViewing view)
        {
            StaticViewed++;
            try
            {
                view.Run();
            }
            catch (Exception thrown)
            {
                global::UnityEngine.Debug.LogException(thrown);
            }
        }

        // An event to what plain C# subscribed: on the objects of the entity `view` shows (`toEntity`), its simulated classes
        // and its Purr components, and to every one of the match (`toAll`)
        static void HearSubscribed(PurrRunner runner, Subscribed sub, PurrHeard record, PurrEntity view, bool toEntity, bool toAll)
        {
            toEntity = toEntity && view != null; // (Destroyed by a script)
            for (var c = 0; sub.Channels != null && c < sub.Channels.Length && runner == running; c++)
            {
                var channel = sub.Channels[c];
                var one = toEntity && channel.HasEntity(record.Verified);
                var all = toAll && channel.HasGlobal(record.Verified);
                if (!one && !all) continue;
                var bytes = runner.HeardPacket.HeardValue(record, sub.Size);
                if (bytes == null || IdentityHost.Current == null) return;
                HeardAs = PurrRunner.Told(record, view);
                channel.Read((IntPtr)bytes, sub.Size);
                try
                {
                    if (one && view.Identities is SimulatedIdentity[] beside) channel.DispatchEntity(beside, record.Verified);
                    for (var i = 0; one && i < view.LiveCount && runner == running; i++) channel.DispatchTo(view.LiveAt(i), record.Verified);
                    if (all && runner == running) channel.DispatchGlobal(record.Verified);
                }
                finally
                {
                    channel.Forget();
                }
            }
        }

        // An event sent to the entity `view` shows: heard by the object of each hearing's class on it
        static void Hear(PurrRunner runner, Hearing[] hearings, in PurrHeard record, PurrEntity view)
        {
            var beside = view.Identities as SimulatedIdentity[];
            if (beside == null || view == null) return; // No simulated class on it, or destroyed by a script
            var host = IdentityHost.Current;
            for (var h = 0; h < hearings.Length; h++)
            {
                var hearing = hearings[h];
                if (hearing.Said.Verified != record.Verified) continue;
                var one = hearing.On(beside);
                if (ReferenceEquals(one, null)) continue;
                var bytes = runner.HeardPacket.HeardValue(record, hearing.Size);
                if (bytes == null || host == null) continue;
                hearing.Said.Read((IntPtr)bytes, hearing.Size);
                Call(hearing, one);
                hearing.Said.Forget();
            }
        }

        // ...and one sent to the world: by every object of each hearing's class that shows an entity
        static void HearAll(PurrRunner runner, Hearing[] hearings, in PurrHeard record)
        {
            var host = IdentityHost.Current;
            for (var h = 0; h < hearings.Length; h++)
            {
                var hearing = hearings[h];
                if (hearing.Said.Verified != record.Verified) continue;
                var bytes = runner.HeardPacket.HeardValue(record, hearing.Size);
                if (bytes == null || host == null) continue;
                var read = false;
                foreach (var c in hearing.Classes)
                {
                    for (var i = 0; i < c.Count; i++)
                    {
                        var one = c.Shown[i];
                        if (ReferenceEquals(one, null) || one.lost) continue;
                        if (!read)
                        {
                            hearing.Said.Read((IntPtr)bytes, hearing.Size);
                            read = true;
                        }
                        Call(hearing, one);
                    }
                }
                if (read) hearing.Said.Forget();
            }
        }

        static void Call(Hearing hearing, SimulatedIdentity one)
        {
            Heard++;
            try
            {
                hearing.Said.Call(one);
            }
            catch (Exception thrown)
            {
                global::UnityEngine.Debug.LogException(thrown, one);
            }
        }
    }
}
