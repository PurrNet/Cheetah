// A hint that code is kept on one thread is a claim about the schedule, and the schedule is purrc's: it is worked
// out from the whole game, and the lowering says the hint from one method's C#. So each such hint names the methods
// it is about, as the schedule names them (LoweringDiagnostic.OneThread), and whoever has the schedule holds the hint
// to it: `purr-cs` with `--purrc` shows none that purrc contradicts, and its tests fail on one (Cli/Program.cs).
//
// Two kinds. A hint the C# alone decides is said wherever the code is compiled, and a test fails where purrc says
// otherwise: the lowering's rule is then wrong. A hint only the whole game decides (Asks) is said where the
// schedule gives the hint's own reason for the method and nowhere else: writing `transform.position` costs a method
// its threads only where an entity of its kind can be under a parent, which no one method shows, and a method kept on
// one thread for something else it does is not told that its `position` did it.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // A hint that a method is kept on one thread, with the method whose code it is in, and where that is a system for
        // each set of classes it runs the same way for (Identity.Inherit, Regions), the ones the hint was made of
        sealed class ThreadHint
        {
            public LoweringDiagnostic Said;
            public IMethodSymbol Method;
            public readonly List<string> Regions = new List<string>();
        }

        readonly List<ThreadHint> threadHints = new List<ThreadHint>();

        // A hint that what is at `at` keeps `code.Method` (or what calls it) on one thread. `asks`: only the whole
        // game decides it, so it is said where the schedule's reason for the method begins with these words (a `*` in
        // them stands for any).
        void ReportThread(SyntaxNode at, string id, string message, string asks = null)
        {
            // What moves another entity after the animation moves a bone, for this tick: an event would come after the step had
            // placed it again, and the bone has no script to hear it
            if (id == "PCS0903" && code.Method != null && HasStageOrder(code.Method, "After", 2))
                return;
            // Said once where one read is two (a Rigidbody2D's mass reads its body and its Weight: Unity.Physics2D.Weight)
            var location = at.GetLocation();
            var said = diagnostics.FirstOrDefault(d => d.Id == id && d.Message == message && d.Location != null && d.Location.SourceTree == location.SourceTree
                                                       && d.Location.SourceSpan.Start == location.SourceSpan.Start);
            if (said != null)
            {
                InRegion(threadHints.FirstOrDefault(h => h.Said == said));
                return;
            }
            int before = diagnostics.Count;
            Report(at, id, message);
            if (diagnostics.Count == before)
                return;
            said = diagnostics[diagnostics.Count - 1];
            said.Asks = asks;
            threadHints.Add(new ThreadHint { Said = said, Method = code.Method });
            InRegion(threadHints[threadHints.Count - 1]);
        }

        // purrc's reasons for a method that changes a component through its World and also reads it so, where the read
        // is what keeps the change from being put off to the end of the method. It puts off most: a guard, a test and
        // a value the change takes go with it. So no C# says which do, and the hint that reading the value as the
        // tick started would help is said where purrc found that it would: "it edits Health through its World, on any
        // entity, and what it reads of Health reaches code that ...", "..., and calls Aim, which reads Health ...".
        string ReadsKeep(Held held) => "it edits *through its World*reads *" + InSchedule(held);

        // ...and for one that changes a component it may have just added
        string AddedKeeps(Held held) => "it edits *" + InSchedule(held) + "*through its World*components it has just added";

        // A component as the schedule names it for the method being written: by its own name in the method's namespace
        string InSchedule(Held held)
        {
            string name = TypeText(held), of = SpaceOf(code.Method) + ".";
            return of.Length > 1 && name.StartsWith(of, StringComparison.Ordinal) && name.IndexOf('.', of.Length) < 0 ? name.Substring(of.Length) : name;
        }

        void InRegion(ThreadHint hint)
        {
            if (hint == null || classRegion == null || !Same(viewed, code.Method?.OriginalDefinition))
                return;
            string name = QualifiedIn(code.Method, classRegion.Root);
            if (!hint.Regions.Contains(name))
                hint.Regions.Add(name);
        }

        static string QualifiedIn(IMethodSymbol method, INamedTypeSymbol root)
        {
            var of = SpaceOf(method);
            return (of.Length == 0 ? "" : of + ".") + ViewNameFor(method, root);
        }

        // Once every method is known: the methods each hint is about, by their names in the schedule
        void NameThreadHints()
        {
            foreach (var hint in threadHints)
                hint.Said.OneThread = hint.Regions.Count > 0 ? hint.Regions : SystemsOf(hint.Method);
        }

        // A method the simulation runs is itself; one it calls is every [Simulate] method that reaches it
        List<string> SystemsOf(IMethodSymbol method)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            var found = new List<string>();
            if (facts.TryGetValue(method, out var own) && own.Entry)
            {
                found.Add(QualifiedMethod(method));
                return found;
            }
            foreach (var entry in facts.Values.Where(f => f.Entry && Has(f.Method, "Simulate")).ToList())
                if (Reaches(entry, method, new HashSet<IMethodSymbol>(SymbolEqualityComparer.Default)))
                    found.AddRange(Regions(entry.Method)?.Select(r => QualifiedIn(entry.Method, r.Root)) ?? new[] { QualifiedMethod(entry.Method) });
            found.Sort(StringComparer.Ordinal);
            return found;
        }

        bool Reaches(Facts from, IMethodSymbol to, HashSet<IMethodSymbol> seen)
        {
            foreach (var site in from.Calls)
            {
                var callee = site.Callee == null ? null : (site.Callee.ReducedFrom ?? site.Callee).OriginalDefinition;
                if (callee == null || !seen.Add(callee))
                    continue;
                if (Same(callee, to) || facts.TryGetValue(callee, out var next) && Reaches(next, to, seen))
                    return true;
            }
            // ...and the methods its raises of C# events call (Identity.Events)
            foreach (var raised in RaisedFrom(from))
                if (seen.Add(raised) && (Same(raised, to) || facts.TryGetValue(raised, out var next) && Reaches(next, to, seen)))
                    return true;
            return false;
        }
    }
}
