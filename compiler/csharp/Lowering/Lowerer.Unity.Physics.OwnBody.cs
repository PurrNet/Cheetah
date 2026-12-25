// Whether the code's own object has a PurrRigidbody (or a PurrRigidbody2D), asked by its own code: `if
// (!TryGetComponent(out PurrRigidbody rb)) return;`, `GetComponent<PurrRigidbody>() != null`, `HasComponent<...>()`.
// A collider with none is in the match on a Body all the same: a Static one, scenery's, and a character's own Kinematic
// one. So the bake marks such an object, where its class asks (the facts' `requires`, OwnBodyNeeds), with the package's
// ColliderOnly, and the object has a body where it has a Body and no ColliderOnly. That's asked of what the entity has
// and not of what its Body holds, so a test waits for no system that changes bodies, and one at a method's top is a
// filter.
//
// Another object's is asked of its Body (Unity.Physics.Kept, BodyOf): a Static one is scenery's, a PurrRigidbody never
// being Static, and one beside a Box3D.CharacterController the character's. A PurrRigidbody2D may be Static (its Body
// Type, or `rb.bodyType` set): the bake marks one that is, or may be made so, with a Box2D.OwnBody, in a game whose code
// asks (the facts' "asksBodies2D" and "setsBodyType2D").
//

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static bool IsOwnBodyType(ITypeSymbol type) => IsRigidbody(type) || IsRigidbody2D(type);
        static string ColliderOnly(ITypeSymbol type) => IsRigidbody2D(type) ? "Box2D.ColliderOnly" : "Box3D.ColliderOnly";

        // ---- The facts ----

        // Whether any code asks if another object has a PurrRigidbody2D, and whether any may make a body Static
        bool asksBodies2D, setsBodyType2D;

        string Bodies2DFacts() => (asksBodies2D ? ",\n  \"asksBodies2D\": true" : "") + (asksBodies2D && setsBodyType2D ? ",\n  \"setsBodyType2D\": true" : "");

        // `rb.bodyType = type`: whether it may be Static, which one that names another type isn't
        void BodyType2DSet(ExpressionSyntax value) =>
            setsBodyType2D |= !(model.GetSymbolInfo(Strip(value)).Symbol is IFieldSymbol named && IsRigidbodyType2D(named.ContainingType) && named.Name != "Static");

        // The classes whose code asks for its own body, and by which package's mark, or what beside it that code needs
        readonly Dictionary<ISymbol, SortedSet<string>> ownBodiesAsked = new Dictionary<ISymbol, SortedSet<string>>(SymbolEqualityComparer.Default);

        void OwnBodyAsked(Facts f, ITypeSymbol type)
        {
            var identity = f.Identity ?? f.Method?.ContainingType;
            if (identity != null)
                OwnBodyNeeds(identity, ColliderOnly(type));
        }

        void OwnBodyNeeds(ISymbol identity, string need)
        {
            if (!ownBodiesAsked.TryGetValue(identity, out var marks))
                ownBodiesAsked[identity] = marks = new SortedSet<string>(StringComparer.Ordinal);
            marks.Add(need);
        }

        // What a class's object is marked with for its code or that of a class above it, where it has no body, and what
        // its body has beside it for code that looks the body up (Unity.Physics.Beside)
        IEnumerable<string> OwnBodyNeeds(INamedTypeSymbol identity)
        {
            var needs = new SortedSet<string>(StringComparer.Ordinal);
            for (var t = identity; t != null && IsIdentity(t); t = t.BaseType)
                if (ownBodiesAsked.TryGetValue(t, out var marks))
                    needs.UnionWith(marks);
            return needs;
        }

        // ---- At a method's top ----

        // A test there of the own body (Identity.Facts, Leading): beside the filter of any component, `without
        // ColliderOnly`; and `if (HasComponent<PurrRigidbody>()) return;`, which no filter says (an object with no Body,
        // or with a collider's), the line it is
        bool OwnBodyFilter(Facts f, StatementSyntax test, Presence term)
        {
            OwnBodyAsked(f, term.Type);
            if (!term.Present)
                f.BodyFilters.Add("without " + ColliderOnly(term.Type));
            else
            {
                if (!f.BodyTests.TryGetValue(test, out var terms))
                    f.BodyTests[test] = terms = new List<Presence>();
                terms.Add(term);
                Asks(f, Access.Read);
            }
            return !term.Present;
        }

        void BodyTestLine(StatementSyntax s, int depth)
        {
            if (code.BodyTests.TryGetValue(s, out var terms))
                Embedded("if (" + string.Join(" || ", terms.Select(t => OwnBodyThere(t.Type, null, true, whole: true))) + ")", ((IfStatementSyntax)s).Statement, depth);
        }

        // ---- Further down ----

        // A test further down a method: `named` where the code reads the body, which the test gives that name. `whole`
        // where nothing is around it
        string OwnBodyThere(ITypeSymbol type, string named, bool present, bool whole)
        {
            string body = named == null ? code.WorldName + ".Has<" + ComponentName(type) + ">(" + code.Own + ")"
                : code.WorldName + ".TryGet<" + ComponentName(type) + ">(" + code.Own + ", out var " + named + ")";
            string text = present ? body + " && !" + OwnColliderOnly(type) : "!" + body + " || " + OwnColliderOnly(type);
            return whole ? text : "(" + text + ")";
        }

        string OwnColliderOnly(ITypeSymbol type)
        {
            OwnBodyAsked(code, type);
            return code.WorldName + ".Has<" + ColliderOnly(type) + ">(" + code.Own + ")";
        }

        // Whether `e` is all its statement asks: an `if`'s or a loop's condition
        static bool IsWholeCondition(ExpressionSyntax e)
        {
            SyntaxNode at = e;
            while (at.Parent is ParenthesizedExpressionSyntax)
                at = at.Parent;
            return at.Parent is IfStatementSyntax || at.Parent is WhileStatementSyntax;
        }
    }
}
