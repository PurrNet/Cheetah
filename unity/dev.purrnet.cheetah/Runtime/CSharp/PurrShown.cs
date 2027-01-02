// Unity's side of shown lines: the lines of a simulated class that only reach Unity's objects, raise a C# event or
// call plain C#, which the lowering takes out of the simulation and the package's generator writes back as plain C#
// in a part of the class. The part implements up to three interfaces, and this is
// what calls them:
//
//  - a line shown once is an event of the match the lowering made (`PurrShown_<assembly>...`: the entity, the line's
//    number, the values it reads). A machine that hears one plays the line on the GameObject showing that entity
//    (IShownOnce.PurrPlay): for the predicted hearing alone, which the engine gives once whatever the rollbacks,
//    also where a correction changed a value the line is handed. An entity gone by the frame that hears its event
//    (a death's effect) has its line played before its GameObject is let go. A call of a [ViewCall] method is such
//    an event too: an object's is played on the object as a View's is, and a static one's, which names no entity,
//    by its class's generated `Purr__Called` (IdentityWeave.ViewCalls), at the frame's end with the others.
//  - a line kept true has no event. It runs the first time its object's fields are stored for an entity
//    (IShownKept.PurrShow(true)), and after each frame's fill for the objects whose fields it follows changed.
//  - a listener the Inspector wires to a UnityEvent of the class, which the build compiled into the simulation, is
//    the match's to call: Unity's own call of it is switched off as the object is first told its entity
//    (IShownWired.PurrQuiet), so the raise's shown line calls only what stays Unity's.
//
// Each frame costs what is shown. A game with no shown lines tests two counts. A frame that hears no made event
// tests one more; a class with lines kept true costs one count read in a frame whose pass found nothing of the
// class changed (PurrIdentities.Unchanged: nothing was stored, so nothing is compared), and in a frame that went
// through it one call, which compares each instance's fields with their copies (IShownKept.PurrChanged), and a
// call for each instance one changed in. Nothing is made.

using System;
using System.Collections.Generic;

namespace PurrNet.Cheetah.Unity
{
    public static unsafe class PurrShown
    {
        /// <summary>
        /// Whether <c>View(() => ...)</c> calls run on this machine. Off by default on dedicated servers. Set it before
        /// the game starts.
        /// </summary>
        public static bool Plays = PlaysAtFirst;

#if UNITY_SERVER
        const bool PlaysAtFirst = false;
#else
        const bool PlaysAtFirst = true;
#endif

        // An event of the running game that a line shown once sends: where each value it carries is in its bytes
        sealed class Made
        {
            internal string Name;
            internal uint Size;
            internal int[] At;  // By value: its offset (an enum's, with its width in bytes above, as IdentityWeave.Integer reads)
            internal bool Said; // That a line of it found no class to play it: once a game
            internal bool Verified; // `View(verified: true, ...)`'s: played for the confirmed hearing, never the predicted one
            internal bool Gone; // ...that one of its entity's object was let go before the server confirmed: once a game
        }

        static Made[] made = Array.Empty<Made>(); // By the schema's type: null for a type that is none
        static bool hears;                        // The game has such events, and a class here plays lines shown once
        static PurrRunner running;
        // The watched classes with lines kept true, and the objects told their entity whose lines haven't run for it
        static readonly List<IdentityClass> kept = new List<IdentityClass>();
        static readonly List<SimulatedIdentity> fresh = new List<SimulatedIdentity>();
        // By class in `kept`: how many times the frame's pass had gone through the class when its instances' fields
        // were last compared with their copies (PurrIdentities.Fills; -1 for never), and how many times they were
        // (the tests)
        static int[] scanned = Array.Empty<int>(), scans = Array.Empty<int>();

        // What the package's tests time a frame's shown lines with, and count: off, a frame tests one bool for it
        internal static bool Timed;
        internal static long TimedTicks, TimedWorst; // Of every frame timed, and of the one that took longest
        internal static long TimedOnce;              // ...and what of it found and played lines shown once
        internal static int TimedPasses;
        static long timedLeaving;
        // By the frame's heard event: the GameObject showing its entity, where its lines are played at the frame's end.
        // Looked up once a frame, before the gone are let go
        static PurrEntity[] heardBy = Array.Empty<PurrEntity>();
        // ...or, a static [ViewCall]'s, what plays it (no entity, so no GameObject): by the frame's heard event too
        static IdentityViewCalls[] heardCall = Array.Empty<IdentityViewCalls>();
        static bool calls; // A class here has static [ViewCall]s
        internal static bool Verified { get; private set; } // A line shown once waits for the server to confirm it
        static int heardCount;
        internal static int Played, Dropped; // Lines shown once played, and events whose entity no GameObject showed

        [global::UnityEngine.RuntimeInitializeOnLoadMethod(global::UnityEngine.RuntimeInitializeLoadType.SubsystemRegistration)]
        static void Hook()
        {
            // With the last Play's statics kept (no domain reload), nothing of it is waiting
            Stopped();
            PurrViews.Reset();
            PurrRunner.ViewsHearingVersion = PurrViews.HearingVersion;
            PurrRunner.ViewsMarkHeard = PurrViews.MarkHeard;
            PurrRunner.ViewsHearVerified = PurrViews.HearsVerified;
            // The classes' [View] and [On<T>, Local] methods are called after the frame's shown lines (PurrViews.cs)
            PurrRunner.ViewsLeaving = runner =>
            {
                Leaving(runner);
                PurrViews.Leaving(runner);
            };
            PurrRunner.ViewsShown = runner =>
            {
                timeLines.Begin();
                Shown(runner);
                timeLines.End();
                timeViews.Begin();
                PurrViews.Shown(runner);
                timeViews.End();
            };
        }

        // The game ended (PurrIdentities.Stopped), or a Play starts
        internal static void Stopped()
        {
            running = null;
            made = Array.Empty<Made>();
            hears = Verified = false;
            kept.Clear();
            fresh.Clear();
            Array.Clear(heardBy, 0, heardBy.Length);
            Array.Clear(heardCall, 0, heardCall.Length);
            calls = false;
            heardCount = 0;
            Played = Dropped = 0;
        }

        // The running game's classes were found (PurrIdentities.Find: as a game starts, as another build of it comes
        // in, as an assembly said more): which of the watched ones have lines kept true, and which of the game's
        // events are lines shown once, which are asked of the match where a class here can play one
        internal static void Found(PurrRunner runner, List<IdentityClass> watched)
        {
            running = runner;
            made = Array.Empty<Made>();
            hears = Verified = false;
            calls = false;
            kept.Clear();
            if (!Plays) return;
            for (var w = 0; w < watched.Count; w++)
            {
                if (typeof(IShownKept).IsAssignableFrom(watched[w].Type)) kept.Add(watched[w]);
            }
            if (scanned.Length < kept.Count)
            {
                scanned = new int[kept.Count];
                scans = new int[kept.Count];
            }
            for (var k = 0; k < kept.Count; k++)
            {
                scanned[k] = -1;
                scans[k] = 0;
            }
            calls = IdentityWeave.ViewCalls.Count > 0;
            var once = calls;
            foreach (var c in IdentityWeave.All) once |= typeof(IShownOnce).IsAssignableFrom(c.Type);
            var schema = runner.schema;
            if (!once || schema == null) return;
            var types = schema.types;
            for (var i = 0; i < types.Length; i++)
            {
                var found = MadeOf(types[i]);
                if (found == null) continue;
                if (made.Length == 0) made = new Made[types.Length];
                made[i] = found;
                runner.Want(found.Name);
                hears = true;
                Verified |= found.Verified;
            }
        }

        // A made event is one the lowering declared (ShownSend, Lowerer.Identity.Shown.cs): `PurrShown_` (or, for a
        // `View(verified: true, ...)`, `PurrShownVerified_`) and the assembly's name, an underscore and a type for each
        // value; `Entity self; int line;` and then the values as a0, a1, ... . Null for any other type, and for one of
        // that name laid out otherwise (Purr written by hand).
        static Made MadeOf(PurrSchemaType type)
        {
            if (type.kind != "event" || type.name == null) return null;
            var verified = type.name.StartsWith("PurrShownVerified_", StringComparison.Ordinal);
            if (!verified && !type.name.StartsWith("PurrShown_", StringComparison.Ordinal)) return null;
            var fields = type.fields;
            if (fields.Length < 2 || type.size < 20) return null;
            if (fields[0].name != "self" || fields[0].kind != "entity" || fields[0].offset != 0 || fields[0].size != 16) return null;
            if (fields[1].name != "line" || fields[1].kind != "int" || fields[1].offset != 16 || fields[1].size != 4) return null;
            var at = new int[fields.Length - 2];
            for (var n = 0; n < at.Length; n++)
            {
                var field = fields[n + 2];
                if (field.name != "a" + n || field.size == 0 || (ulong)field.offset + field.size > type.size || field.offset >= 1u << 24) return null;
                at[n] = field.kind == "enum" ? (int)(field.offset | field.size << 24) : (int)field.offset;
            }
            return new Made { Name = type.name, Size = type.size, At = at, Verified = verified };
        }

        // An object is told its entity (PurrIdentities.Tell): what its class's generated part implements is asked
        // once, here, so no frame casts; one with lines kept true has them run when its fields are first stored
        internal static void Told(SimulatedIdentity one)
        {
            if (one.shownState != 0) return; // Told again as a class was added beside it
            one.shownState = 2;
            if (!Plays) return;
            // The Inspector's listeners the match calls: Unity's own call of them is switched off before a raise's
            // shown line can play (IShownWired)
            (one as IShownWired)?.PurrQuiet();
            one.once = one as IShownOnce;
            one.kept = one as IShownKept;
            if (one.kept == null) return;
            one.shownState = 1;
            fresh.Add(one);
        }

        // ...and shows none (PurrIdentities.Unbound): the next entity it shows is shown from the first again
        internal static void Untold(SimulatedIdentity one)
        {
            one.shownState = 0;
            one.once = null;
            one.kept = null;
        }

        // Before the GameObjects of the entities the frame's packet hasn't are let go: each made event's object is
        // found, and the lines of the ones about to go are played
        static void Leaving(PurrRunner runner)
        {
            heardCount = 0;
            if (!hears || runner != running || runner.HeardPacket.HeardCount == 0) return;
            if (!Timed)
            {
                Find(runner);
                return;
            }
            var started = System.Diagnostics.Stopwatch.GetTimestamp();
            Find(runner);
            var took = System.Diagnostics.Stopwatch.GetTimestamp() - started;
            timedLeaving += took;
            TimedOnce += took;
        }

        static readonly global::Unity.Profiling.ProfilerMarker timeLines = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Shown.Lines");
        static readonly global::Unity.Profiling.ProfilerMarker timeViews = new global::Unity.Profiling.ProfilerMarker("PurrNet.Cheetah.Show.Shown.Views");

        // At the frame's end. First the lines kept true: every one of an object whose fields were stored for its
        // entity the first time, then the ones whose fields changed. Then the lines shown once the frame heard, in
        // the order they were sent. (Unity runs a method's lines in the order written; here a frame's kept lines
        // come before its once lines, whichever was written first.)
        static void Shown(PurrRunner runner)
        {
            if (runner != running) return;
            if (!Timed)
            {
                Frame(runner);
                return;
            }
            var started = System.Diagnostics.Stopwatch.GetTimestamp();
            Frame(runner);
            var took = System.Diagnostics.Stopwatch.GetTimestamp() - started + timedLeaving;
            timedLeaving = 0;
            TimedTicks += took;
            if (took > TimedWorst) TimedWorst = took;
            TimedPasses++;
        }

        static void Frame(PurrRunner runner)
        {
            if (fresh.Count > 0) First();
            for (var k = 0; k < kept.Count; k++)
            {
                // A class the frame's pass didn't go through (PurrIdentities.Unchanged) had no field stored since
                // its instances were last compared: none has a line to run, and none is read
                var fills = PurrIdentities.Fills(kept[k]);
                if (fills == scanned[k]) continue;
                scanned[k] = fills;
                scans[k]++;
                Changed(kept[k]);
            }
            if (heardCount == 0) return;
            if (!Timed)
            {
                Play(runner);
                return;
            }
            var started = System.Diagnostics.Stopwatch.GetTimestamp();
            Play(runner);
            TimedOnce += System.Diagnostics.Stopwatch.GetTimestamp() - started;
        }

        // How many frames compared `type`'s instances' fields with their copies since its game's classes were found:
        // it stays where a frame's pass found nothing of the class changed. -1 for a class with no line kept true
        // (the tests)
        internal static int Scans(Type type)
        {
            for (var k = 0; k < kept.Count; k++)
            {
                if (kept[k].Type == type) return scans[k];
            }
            return -1;
        }

        // The objects told their entity since: each whose fields the frame stored has every line kept true run, once
        // for that entity. One whose component the packet in hand hasn't yet (asked of the match this frame) waits
        // for the next.
        static void First()
        {
            var count = fresh.Count; // What a line's own code has told meanwhile is the next frame's
            var waiting = 0;
            for (var i = 0; i < count; i++)
            {
                var one = fresh[i];
                if (one.shownState != 1) continue; // Let go since
                var c = one.listed;
                // A class the frame doesn't go through has no field stored (the running game hasn't its component,
                // or has it otherwise: said as the classes were found): nothing of it is true to show
                if (c == null)
                {
                    one.shownState = 2;
                    continue;
                }
                if (c.Rows[one.slot] == IntPtr.Zero)
                {
                    fresh[waiting++] = one;
                    continue;
                }
                one.shownState = 2;
                try
                {
                    one.kept.PurrShow(true);
                }
                catch (Exception thrown)
                {
                    global::UnityEngine.Debug.LogException(thrown, one);
                }
            }
            fresh.RemoveRange(waiting, count - waiting);
        }

        // A class's lines kept true, for each instance one of whose followed fields the frame's fill changed: found
        // by the class's own generated code in one call (IShownKept.PurrChanged, which compares each instance's
        // fields with the copies its part keeps), so a frame that changed nothing calls nothing more. A line's own
        // code may let objects go as it runs: the class's lists are read again after each.
        static void Changed(IdentityClass c)
        {
            if (c.Count == 0) return;
            var scan = c.Shown[0].kept;
            if (scan == null) return;
            for (var i = scan.PurrChanged(c.Shown, c.Rows, 0, c.Count); i < c.Count; i = scan.PurrChanged(c.Shown, c.Rows, i + 1, c.Count))
            {
                var one = c.Shown[i];
                if (one.shownState != 2) continue; // Its first show is still to come, with every line
                try
                {
                    one.kept.PurrShow(false);
                }
                catch (Exception thrown)
                {
                    global::UnityEngine.Debug.LogException(thrown, one);
                }
            }
        }

        // The frame's made events, each for the GameObject showing its entity. A line is shown for the predicted
        // hearing, when its tick first runs here and never again; a `View(verified: true, ...)` for the confirmed one,
        // once the server confirmed the tick, and never for the predicted (the engine hears each once). One whose
        // entity the packet hasn't is played now, on the object the runner lets go next; the others wait for the
        // frame's end, when their objects' fields are the frame's.
        static void Find(PurrRunner runner)
        {
            // The frame's events as it first heard them, taken again after each line (PurrRunner.HeardPacket): one whose
            // code has the packet written again leaves them, and their places here, where they were
            var count = runner.HeardPacket.HeardCount;
            if (heardBy.Length < count)
            {
                heardBy = new PurrEntity[count > heardBy.Length * 2 ? count : heardBy.Length * 2];
                heardCall = new IdentityViewCalls[heardBy.Length];
            }
            heardCount = count;
            for (var i = 0; i < count; i++)
            {
                heardBy[i] = null;
                heardCall[i] = null;
                var record = runner.HeardPacket.Heard(i);
                if (record.Type >= (uint)made.Length) continue;
                var sent = made[record.Type];
                if (sent == null || record.Verified != sent.Verified) continue;
                var bytes = runner.HeardPacket.HeardValue(record, sent.Size);
                if (bytes == null) continue;
                // A static [ViewCall]'s names no entity: its class plays it, at the frame's end. (An object's line
                // whose entity is none, a call on a reference that held nothing, is no class's call and is dropped below.)
                if (calls && (*(ulong*)bytes | *(ulong*)(bytes + 8)) == 0 && IdentityWeave.ViewCalls.TryGetValue(*(int*)(bytes + 16), out var call))
                {
                    heardCall[i] = call;
                    continue;
                }
                var view = runner.ViewFor(*(ulong*)bytes, *(ulong*)(bytes + 8));
                if (ReferenceEquals(view, null))
                {
                    if (runner.HearLater(i, *(ulong*)bytes, *(ulong*)(bytes + 8))) continue; // Its scene is loading
                    // No GameObject shows it: an entity with none, or one spawned and gone between two frames, or
                    // (for a View that waits for the server) one let go before the server confirmed the tick
                    Dropped++;
                    if (sent.Verified && !sent.Gone)
                    {
                        sent.Gone = true;
                        global::UnityEngine.Debug.LogWarning($"Purr: a `View(verified: true, ...)` ({sent.Name}, line {*(int*)(bytes + 16)}) didn't play, because its entity's GameObject was already gone when the server confirmed it. Use `View(() => ...)`, which plays right away.");
                    }
                    continue;
                }
                if (view.Seen) heardBy[i] = view;
                else One(view, sent, bytes);
            }
        }

        // At the frame's end: the lines of the objects that stay, in the order they were sent
        static void Play(PurrRunner runner)
        {
            var count = heardCount < runner.HeardPacket.HeardCount ? heardCount : runner.HeardPacket.HeardCount;
            heardCount = 0;
            for (var i = 0; i < count; i++)
            {
                var view = heardBy[i];
                var call = heardCall[i];
                if (ReferenceEquals(view, null) && call == null) continue;
                heardBy[i] = null;
                heardCall[i] = null;
                // (A line's own code may have ended the game: nothing of it is played then)
                var record = runner.HeardPacket.Heard(i);
                if (record.Type >= (uint)made.Length) return;
                var sent = made[record.Type];
                if (sent == null) return;
                var bytes = runner.HeardPacket.HeardValue(record, sent.Size);
                if (bytes == null) continue;
                if (call != null) Static(call, sent, bytes);
                else One(view, sent, bytes);
            }
        }

        // A made event's text, by the place the event has for it: read from the frame's events as they were sent
        // (PurrRunner.HeardPacket), whose strings the event's fields name. One delegate for every line played
        static readonly Func<int, string> HeardText = handle => running != null ? running.HeardPacket.Text((uint)handle) : string.Empty;

        // A static [ViewCall]: its class's own `Purr__Called` runs the method with the values the call sent
        static void Static(IdentityViewCalls call, Made sent, byte* bytes)
        {
            var values = new ShownValues((IntPtr)bytes, sent.At, HeardText);
            try
            {
                call(*(int*)(bytes + 16), ref values);
            }
            catch (Exception thrown)
            {
                global::UnityEngine.Debug.LogException(thrown);
            }
            Played++;
        }

        static void One(PurrEntity view, Made sent, byte* bytes)
        {
            var beside = view.Identities as SimulatedIdentity[];
            if (beside == null || view == null) return; // No simulated class on it, or destroyed by a script
            var line = *(int*)(bytes + 16);
            var values = new ShownValues((IntPtr)bytes, sent.At, HeardText);
            var played = false;
            for (var b = 0; b < beside.Length && !played; b++)
            {
                var one = beside[b];
                var once = one.once;
                if (once == null) continue;
                try
                {
                    played = once.PurrPlay(line, ref values);
                }
                catch (Exception thrown)
                {
                    played = true;
                    global::UnityEngine.Debug.LogException(thrown, one);
                }
            }
            if (played) Played++;
            else if (!sent.Said)
            {
                sent.Said = true;
                global::UnityEngine.Debug.LogError($"Purr: the game sent line {line} of {sent.Name} for {view.name}, which has no such View. The scripts changed since the game was built. Build it again (see the Console if it fails).", view);
            }
        }
    }
}
