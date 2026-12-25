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
        // Each hint that a method is kept on one thread, with the method whose code it is in
        readonly List<KeyValuePair<LoweringDiagnostic, IMethodSymbol>> threadHints = new List<KeyValuePair<LoweringDiagnostic, IMethodSymbol>>();

        // A hint that what is at `at` keeps `code.Method` (or what calls it) on one thread. `asks`: only the whole
        // game decides it, so it is said where the schedule's reason for the method begins with these words.
        void ReportThread(SyntaxNode at, string id, string message, string asks = null)
        {
            // Said once where one read is two (a Rigidbody2D's mass reads its body and its Weight: Unity.Physics2D.Weight)
            var location = at.GetLocation();
            if (diagnostics.Any(d => d.Id == id && d.Message == message && d.Location != null && d.Location.SourceTree == location.SourceTree
                                     && d.Location.SourceSpan.Start == location.SourceSpan.Start))
                return;
            int before = diagnostics.Count;
            Report(at, id, message);
            if (diagnostics.Count == before)
                return;
            var said = diagnostics[diagnostics.Count - 1];
            said.Asks = asks;
            threadHints.Add(new KeyValuePair<LoweringDiagnostic, IMethodSymbol>(said, code.Method));
        }

        // Once every method is known: the methods each hint is about, by their names in the schedule
        void NameThreadHints()
        {
            foreach (var hint in threadHints)
                hint.Key.OneThread = SystemsOf(hint.Value);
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
                    found.Add(QualifiedMethod(entry.Method));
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
