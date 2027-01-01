// What is asked of all the methods learned, kept by what it's asked by: a big game has thousands of them, and each of its
// classes and hints asks. Only `Keep` adds a method to `facts`, and it adds here with it.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The methods of each class, in the order they were learned (Facts.Nth)
        readonly Dictionary<INamedTypeSymbol, List<Facts>> factsIn = new Dictionary<INamedTypeSymbol, List<Facts>>(SymbolEqualityComparer.Default);

        // The methods whose code calls each (CallersOf), with the first `Facts.CallsKept` calls of each
        readonly Dictionary<IMethodSymbol, List<Facts>> callers = new Dictionary<IMethodSymbol, List<Facts>>(SymbolEqualityComparer.Default);

        // Whether each body a call through a class was asked of uses what a class under that overrides (UsesOverridden)
        readonly Dictionary<INamedTypeSymbol, Dictionary<IMethodSymbol, bool>> overridden = new Dictionary<INamedTypeSymbol, Dictionary<IMethodSymbol, bool>>(SymbolEqualityComparer.Default);

        void Keep(Facts f)
        {
            f.Nth = learned.Count;
            learned.Add(f);
            facts[f.Method] = f;
            Unsettle(f);
            overridden.Clear(); // (what was worked out from all of them)
            if (f.Method.ContainingType == null)
                return;
            if (!factsIn.TryGetValue(f.Method.ContainingType, out var list))
                factsIn[f.Method.ContainingType] = list = new List<Facts>();
            list.Add(f);
        }

        // All of its code has been read: what was asked of it before (it may be settled as it's learned) is no longer so
        void Whole(Facts f)
        {
            Unsettle(f);
            overridden.Clear();
            if (f.CallsKept == 0)
                return;
            callers.Clear();
            foreach (var other in learned)
                other.CallsKept = 0;
        }

        // The methods of the class, its static ones too...
        IReadOnlyList<Facts> FactsIn(INamedTypeSymbol type) => factsIn.TryGetValue(type, out var list) ? list : (IReadOnlyList<Facts>)Array.Empty<Facts>();

        // ...and those that run for its objects (`Facts.Identity`)
        IEnumerable<Facts> FactsOn(INamedTypeSymbol type) => FactsIn(type).Where(f => f.Identity != null);

        // ---- What calls what ----

        static void Add(Dictionary<IMethodSymbol, List<Facts>> to, IMethodSymbol callee, Facts caller)
        {
            if (!to.TryGetValue(callee, out var list))
                to[callee] = list = new List<Facts>();
            if (list.Count == 0 || list[list.Count - 1] != caller)
                list.Add(caller);
        }

        // (the method a call names, and no body beside it that an open call may run)
        Dictionary<IMethodSymbol, List<Facts>> CallersOf()
        {
            foreach (var f in learned)
                for (; f.CallsKept < f.Calls.Count; f.CallsKept++)
                    if (f.Calls[f.CallsKept].Callee is IMethodSymbol callee)
                        Add(callers, (callee.ReducedFrom ?? callee).OriginalDefinition, f);
            return callers;
        }

        // The methods that come to one of these by what they call, whatever is between: with `helpers`, no other method that Purr runs
        static HashSet<Facts> ComeTo(IEnumerable<IMethodSymbol> methods, Dictionary<IMethodSymbol, List<Facts>> callers, bool helpers = false)
        {
            var come = new HashSet<Facts>();
            var next = new Queue<IMethodSymbol>(methods);
            while (next.Count > 0)
                if (callers.TryGetValue(next.Dequeue(), out var by))
                    foreach (var caller in by)
                        if (come.Add(caller) && !(helpers && caller.Entry))
                            next.Enqueue(caller.Method);
            return come;
        }
    }
}
