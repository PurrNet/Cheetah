// A struct component is a value in C#: `var armor = GetComponent<Armor>();`, and `TryGetComponent(out Armor armor)` where
// the method doesn't write through it, is a copy, which goes on saying what it was when it was taken. A method that
// changes nothing between can read the component itself by that name. One that may change it keeps the copy C# makes.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // In `Reach`: whether a local that names a component of `f`'s entity is found to be a copy of its own
        bool ReachCopies(Facts f)
        {
            bool changed = false;
            foreach (var copy in f.Candidates.Where(c => c.Value.Type.TypeKind == TypeKind.Struct && !c.Value.Written).ToList())
                if (f.Aliases.TryGetValue(copy.Key, out var own) && MayBeChanged(f, own))
                {
                    f.Aliases.Remove(copy.Key);
                    f.Inline[copy.Value.Call] = own;
                    changed = true;
                }
            return changed;
        }

        // By the method itself, by a reference to any object, or by what the method is handed to change
        static bool MayBeChanged(Facts f, Bound own) =>
            own.Use == Access.Write || f.World == Access.Write
            || f.Method.Parameters.Any(p => (p.RefKind == RefKind.Ref || p.RefKind == RefKind.Out) && Same(p.Type, own.Type));

        // After a test at the top that is the method's filter: each copy it gives, `var armor = ownArmor;`
        void CopiesTested(StatementSyntax test, int depth)
        {
            foreach (var copy in code.Candidates)
                if (copy.Value.Leading && copy.Value.Declarator == null && test.Span.Contains(copy.Value.Call.Span) && code.Inline.TryGetValue(copy.Value.Call, out var own))
                    Line(depth, "var " + copy.Key.Name + " = " + own.Name + ";");
        }
    }
}
