// A function handed an object of the game's (`void Tick(Cat cat)`) has that object's component, which is quick to read and
// change. That is enough while what it calls on it uses the component's own fields and the entity. A method that reaches
// more of the object (its transform, its body, another of its components, its place in the world), or whose body turns on
// the object's class, needs the object itself: the function is then handed that, as where it tests or keeps it
// (IsReferenceParameter). So does a field of a class above the component's, which the object has in another component: a
// function has none but those of the entity it runs for.
//
// What a method reaches is known once everything it calls is studied, and what a function is handed changes the study of
// each of its callers. So the study begins again with what it found, which a game that has no such call never does.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The parameters found so: handed the object itself
        HashSet<IParameterSymbol> whole = new HashSet<IParameterSymbol>(SymbolEqualityComparer.Default);

        // A lowerer that has done its study, by `study`: `make` gives a new one each time, over the same bound files
        static Lowerer Studying(Func<Lowerer> make, Action<Lowerer> study)
        {
            for (var known = new HashSet<IParameterSymbol>(SymbolEqualityComparer.Default); ;)
            {
                var lowerer = make();
                lowerer.whole = known;
                study(lowerer);
                if (!lowerer.FindsWhole())
                    return lowerer;
            }
        }

        // Whether the study found a parameter that has to be handed whole, and wasn't
        bool FindsWhole()
        {
            int before = whole.Count;
            void add(Bound handed)
            {
                if (handed.Parameter.RefKind == RefKind.None)
                    whole.Add(handed.Parameter.OriginalDefinition);
            }
            foreach (var f in facts.Values)
                foreach (var site in f.Calls)
                    if (HandedComponent(f, site.Receiver) && NeedsWhole(site))
                        add(site.Receiver);
            var above = facts.Values.SelectMany(f => Handed(f).Where(b => b.OfAbove).Select(b => (Of: f, Bound: b))).ToList();
            if (above.Count > 0)
            {
                var others = OfOthers();
                foreach (var (f, handed) in above)
                    if (f.Identity != null || IsMember(f.Method) || others.Contains(handed))
                        add(handed);
            }
            return whole.Count > before;
        }

        // The components functions are handed that some call passes of another entity than the one it is for
        HashSet<Bound> OfOthers()
        {
            var others = new HashSet<Bound>();
            for (bool changed = true; changed;)
            {
                changed = false;
                foreach (var f in facts.Values)
                    foreach (var site in f.Calls)
                        foreach (var argument in site.Arguments)
                            if (argument.Bound == null || HandedComponent(f, argument.Bound) && (IsMember(f.Method) || others.Contains(argument.Bound)))
                                foreach (var callee in BodiesOf(site))
                                    if (callee != null && argument.Parameter.Ordinal < callee.Method.Parameters.Length
                                        && callee.Aliases.TryGetValue(callee.Method.Parameters[argument.Parameter.Ordinal], out var handed))
                                        changed |= others.Add(handed);
            }
            return others;
        }

        // Whether a call on a component the code is handed reaches more of the object than that and its entity (what
        // HandedRefused and HandedLineageRefused say where it can't be handed more)
        bool NeedsWhole(CallSite site)
        {
            var (called, of) = (site.Callee.OriginalDefinition, site.Receiver.Type);
            if (called.IsStatic || !IsIdentity(called.ContainingType))
                return false;
            if (site.Node == null ? !Same(called.ContainingType, of) || !RunsAsWritten(called, of)
                : Inherits && (BaseIdentity(of) != null || HasSubclasses(of) || !Same(called.ContainingType, of)))
                return true;
            return BodiesOf(site).Any(body => body != null && (body.Placed || BeyondOf(body).Count > 0));
        }
    }
}
