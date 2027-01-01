// A method that is handed a component of any object's (`void Take(Shield other)`, where `other` is what
// GetComponent<Shield>() gave) and only reads it is handed the component itself: `in Shield other`, which purrc reads
// again wherever it may have changed since the method began, as it does what an object has of its own, for every front end
// (given_handed.inc).
//
// A struct's or a data class's method can't be: a Purr method is given nothing but what its call passes. Where it may
// change such a component some other way too, `other` may be the one it changes: it takes it as one it changes.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool HandedItself(Facts f) => !f.Entry && !IsMember(f.Method);

        // A struct's or a data class's method that is handed an object's component, which alone asks what may change (Facts.Changes)
        bool AsksChanges(Facts f) => IsMember(f.Method) && Handed(f).Any(b => IsIdentity(b.Type));

        // In `Reach`: whether anything new is known of `f`, of the components that it or what it calls may change
        bool ReachHanded(Facts f)
        {
            if (!f.ChangesAsked)
                return false;
            bool changed = false;
            foreach (var reached in f.Edited.Concat(Bounds(f).Where(b => b.Use == Access.Write).Select(b => b.Type)).Concat(f.Lookups.Values.Where(l => l.Written).Select(l => l.Type)).ToList())
                changed |= f.Changes.Add(reached);
            foreach (var callee in f.Calls.SelectMany(BodiesOf).Concat(RaisedFrom(f).Select(m => facts.TryGetValue(m, out var heard) ? heard : null)).Where(c => c != null && c != f).ToList())
                foreach (var reached in callee.Changes)
                    changed |= f.Changes.Add(reached);
            if (IsMember(f.Method))
                foreach (var handed in Handed(f).Where(b => b.Use == Access.Read && IsIdentity(b.Type) && f.Changes.Contains(b.Type)).ToList())
                    changed |= Raise(ref handed.Use, Access.Write);
            return changed;
        }

        static IEnumerable<Bound> Bounds(Facts f) => f.Self == null ? f.Components : f.Components.Concat(new[] { f.Self });

        static IEnumerable<Bound> Handed(Facts f) => f.Entry ? Enumerable.Empty<Bound>() : f.Aliases.Where(a => a.Key is IParameterSymbol).Select(a => a.Value).Distinct();

        // The bodies a call may run: one, or those of the classes its object may be of
        IEnumerable<Facts> BodiesOf(CallSite site)
        {
            if (openSites.TryGetValue(site, out var targets))
                return targets.Select(target => facts.TryGetValue(target, out var body) ? body : null).ToList();
            return facts.TryGetValue(site.Callee, out var callee) ? new[] { callee } : Array.Empty<Facts>();
        }
    }
}
