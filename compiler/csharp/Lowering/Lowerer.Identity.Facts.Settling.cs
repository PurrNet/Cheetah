// Settling: what callers hold for the methods they call, then the names. The study settles the whole game once. A method that
// is learned as the code is written (a data class's, a constructor) is settled with what it changes alone: the methods that run
// it, then those that run these. A big game learns thousands of them so, and nothing comes of looking at all the others.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Whether all are settled again each time, which has to come to the same: what the tests lower each game again with
        internal static bool SettlesAll = false;

        // The methods in the order they were learned (Facts.Nth)
        readonly List<Facts> learned = new List<Facts>();

        // Those to settle, by their Nth: each that was learned or has changed since the last settling. `Reach` goes over them in
        // order, and what has to be looked at again at or before the one it is at waits for its next round
        SortedSet<int> unsettled = new SortedSet<int>(), nextRound = new SortedSet<int>();
        int reachedTo = -1;

        // ...those to name again...
        readonly SortedSet<int> unnamed = new SortedSet<int>();

        // ...and those whose code has been written since, which may have asked for more as it was (a static, a query)
        readonly HashSet<Facts> loweredSince = new HashSet<Facts>();
        Facts codeNow;

        // The facts of the code being lowered, or null where there are none (a property, an operator, a constant)
        Facts code
        {
            get => codeNow;
            set
            {
                codeNow = value;
                if (value != null)
                    loweredSince.Add(value);
            }
        }

        // The methods that run each (Runs), of those settled
        readonly Dictionary<IMethodSymbol, HashSet<Facts>> runners = new Dictionary<IMethodSymbol, HashSet<Facts>>(SymbolEqualityComparer.Default);

        void Unsettle(Facts f) => (f.Nth > reachedTo ? unsettled : nextRound).Add(f.Nth);

        // It is something else than it was: whoever runs it looks at it again
        void Changed(Facts f)
        {
            Unsettle(f);
            unnamed.Add(f.Nth);
            if (runners.TryGetValue(f.Method, out var by))
                foreach (var runner in by)
                    Unsettle(runner);
        }

        void Settle()
        {
            // (one may be learned, and settled, as others are)
            int outer = reachedTo;
            reachedTo = -1;
            unsettled.UnionWith(nextRound);
            nextRound.Clear();
            foreach (var f in loweredSince)
                unsettled.Add(f.Nth);
            loweredSince.Clear();
            code = codeNow;
            if (SettlesAll)
                unsettled.UnionWith(learned.Select(f => f.Nth));
            LayerMatrixLate2D();

            var all = unsettled.Select(n => learned[n]).ToList();
            foreach (var f in all)
            {
                foreach (var run in Runs(f))
                {
                    if (!runners.TryGetValue(run, out var by))
                        runners[run] = by = new HashSet<Facts>();
                    by.Add(f);
                }
                // The frame's own time for code only this machine's reaches; the tick's for the simulation's
                bool local = f.Local && !f.Match;
                f.Time = f.Time || f.UsesTick || f.UsesDelta && !local;
                // The devices, for what reads them where a method can be handed any (Identity.Input); the screen (Identity.Screen)
                SettleScreen(f);
                f.Devices = f.Devices || f.DevicesParameter != null || f.ReadsDevices && NoDevices(f) == null;
                // The layer matrix the code changes, which a method that reads it is handed (Unity.Physics2D.LayerMatrix)
                SettleLayerReads2D(f);
            }
            SettleSnapped(); // Whose writes of a body's place are its Transform's too (Unity.Physics.Snap)
            foreach (var f in all.Where(f => f.Above))
            {
                Raise(ref f.World, Access.Read);
                f.Placed = true;
            }
            foreach (var f in all)
                Changed(f);
            AskChanges();
            Reach();
            SettleSampled(); // Who reads Godot's actions for an input's `Sample` (Godot.InputMap)
            var named = unnamed.Select(n => learned[n]).ToList();
            unnamed.Clear();
            foreach (var f in named)
                Name(f);
            if (named.Any(f => f.Queries.Count > 0))
                ReadQueries();
            reachedTo = outer;
        }

        // A query a method hands a function is bound as the function reads it: the rows' component where any function down the
        // calls reads their fields
        void ReadQueries()
        {
            var all = learned.Where(f => f.Queries.Count > 0).ToList();
            foreach (var f in all)
                foreach (var query in f.Queries)
                    query.Read = ReadHere(f, query);
            for (bool changed = true; changed;)
            {
                changed = false;
                foreach (var f in all)
                {
                    foreach (var site in f.Calls)
                    {
                        // (a function says its own, and purrc hands them on, but to one a struct's method calls: PassesForMember)
                        if (!facts.TryGetValue(site.Callee, out var callee) || callee.Entry || !IsMember(callee.Method) && !IsMember(f.Method) && !f.ForMember)
                            continue;
                        foreach (var query in callee.Queries.Where(q => q.Read))
                        {
                            var mine = f.Queries.FirstOrDefault(q => SameQuery(q, query));
                            if (mine == null || mine.Read)
                                continue;
                            mine.Read = changed = true;
                        }
                    }
                }
            }
        }

        // Those of which it's asked what they change (Facts.ChangesAsked), for what is being settled: a struct's method that is
        // handed a component, and all it runs
        void AskChanges()
        {
            var asked = new Stack<Facts>();
            void ask(Facts f)
            {
                foreach (var run in Runs(f))
                    if (facts.TryGetValue(run, out var body) && !body.ChangesAsked)
                        asked.Push(body);
            }
            foreach (int n in unsettled.ToList())
                if (learned[n].ChangesAsked)
                    ask(learned[n]);
                else if (AsksChanges(learned[n]))
                    asked.Push(learned[n]);
            while (asked.Count > 0)
            {
                var f = asked.Pop();
                if (f.ChangesAsked)
                    continue;
                f.ChangesAsked = true;
                Unsettle(f);
                ask(f);
            }
        }

        // Round after round over those to settle until nothing changes
        void Reach()
        {
            for (bool changed = true; changed;)
            {
                changed = false;
                reachedTo = -1;
                // Where a component looked up through the World is read or changed, which asks the World of its method
                foreach (int n in unsettled.ToList())
                    foreach (var lookup in learned[n].Lookups.Values)
                        if (Place(learned[n], lookup))
                        {
                            changed = true;
                            Changed(learned[n]);
                        }
                // An AddComponent that has to give its entity a Transform asks the World whether it has one
                foreach (var f in learned.Where(f => f.Adds.Count > 0).ToList())
                    foreach (var added in f.Adds)
                        if (f.World == Access.None && (GivesTransform(f, added.Call, added.Type) || IsLink(added.Type)) && Raise(ref f.World, Access.Read)) // (...and one of a link, whether it has one already)
                        {
                            changed = true;
                            Changed(f);
                        }
                while (unsettled.Count > 0)
                {
                    reachedTo = unsettled.Min;
                    unsettled.Remove(reachedTo);
                    var f = learned[reachedTo];
                    bool reached = ReachCalls(f);
                    reached |= ReachHanded(f); // (Identity.Facts.Handed)
                    reached |= ReachCopies(f); // (Identity.Copies)
                    if (reached)
                        Changed(f);
                    changed |= reached;
                }
                (unsettled, nextRound) = (nextRound, unsettled);
            }
        }
    }
}
