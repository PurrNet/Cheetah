// What the packages keep beside a body, for a body the method isn't handed: another object's (`target.MovePosition(p)`,
// `hit.rigidbody.constraints = ...`, a PurrRigidbody kept in a field), or the code's own, looked up in the middle of a
// method (`if (TryGetComponent(out PurrRigidbody rb)) rb.MovePosition(p);`): the Target a move sets
// (Unity.Physics.Move, Unity.Physics2D.Move) and the BodySettings its constraints are kept in
// (Unity.Physics.Constraints).
//
// - Another object's: the build can't tell which objects that may be, so a game whose code does gives every one of its
//   bodies one (the facts' "sendsEveryBody", "sendsEveryBody2D" and "locksEveryBody"), and only such a game.
//   It's read through the World
//   and changed in an Edit of its own, as a Rigidbody2D's Weight is (Unity.Physics2D.Weight).
// - The code's own, looked up: its class says it needs one (the facts' `requires`, as a body the method is handed
//   does), so only its objects have one; an object of the class with no body gets none.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // The facts' names of what every body of the game has, or every object's colliders (Unity.Physics.Colliders), as its
        // code needs it of an object not its own
        readonly SortedSet<string> everyBody = new SortedSet<string>(System.StringComparer.Ordinal);

        string EveryBodyFacts() => string.Concat(everyBody.Select(name => ",\n  \"" + name + "\": true"));

        // The component `type` of the entity `body` names, as a reference: another's as its body is named, the own one's
        static Held BesideBody(Held body, INamedTypeSymbol type) =>
            new Held { Kind = Hold.Reference, Type = type, Of = body.Kind == Hold.Reference ? body.Type : null, Entity = body.Entity, Variable = body.Variable, Previous = body.Previous, OfOwn = body.Kind != Hold.Reference };

        // The body `receiver` names, where it isn't one the method is handed. Null for one that is, and for no body
        Held BodyNotHanded(ExpressionSyntax receiver, Facts f) =>
            receiver != null && f != null && BoundOf(receiver, f) == null && HeldOf(receiver, f) is Held held
            && (held.Kind is Hold.Reference or Hold.Lookup || held.Kind == Hold.Own && held.Bound == null) && IsMovedBody(held.Type) ? held : null;

        // Whether a type is one of what's kept beside a body here
        static bool IsBesideBody(ITypeSymbol type) => IsBodyTarget(type) || IsBodySettings(type) || IsBodyTarget2D(type);

        // The facts of a use of `type` beside a body the method isn't handed: said for the game, or for the own class
        void BesideBodyFacts(Facts f, ExpressionSyntax receiver, INamedTypeSymbol type, Access use, string every)
        {
            if (!(BodyNotHanded(receiver, f) is Held body))
                return;
            f.Entity |= body.Kind != Hold.Reference;
            Reached(f, BesideBody(body, type), use);
            var identity = f.Identity ?? f.Method?.ContainingType;
            if (body.Kind == Hold.Reference || identity == null || !IsIdentity(identity))
                everyBody.Add(every);
            else
                OwnBodyNeeds(identity, ComponentName(type));
        }

        // Whether `id` names a looked up body only for what is kept beside it, which reads nothing of the body
        static bool NamesBeside(IdentifierNameSyntax id, Facts f) =>
            id.Parent is MemberAccessExpressionSyntax m && m.Expression == id && f.Model.GetSymbolInfo(m).Symbol is ISymbol member
            && (IsWeight2D(member) || IsRigidbodyLock(member) || IsBodyMove(member));

        // `rb.MovePosition(...)` and the others that set a Target
        static bool IsBodyMove(ISymbol symbol) =>
            symbol is IMethodSymbol method && (IsRigidbody(method.ContainingType) && RigidbodyMoves.Contains(method.Name) || IsRigidbody2D(method.ContainingType) && Rigidbody2DMoves.Contains(method.Name));

        // What a move of a body the method isn't handed changes, or a set of its constraints: its Edit's (Identity.References, WriteOf)
        Held BesideMoved(InvocationExpressionSyntax call, IMethodSymbol method) =>
            code != null && IsBodyMove(method) && BodyNotHanded(ReceiverOf(call), code) is Held body && !body.Previous
                ? BesideBody(body, IsRigidbody2D(method.ContainingType) ? BodyTarget2D : BodyTarget) : null;

        Held BesideLocked(ExpressionSyntax left) =>
            code != null && Strip(left) is ExpressionSyntax m && (m is MemberAccessExpressionSyntax || m is MemberBindingExpressionSyntax) && IsRigidbodyLock(ModelOf(m).GetSymbolInfo(m).Symbol)
            && BodyNotHanded(ReceiverOf(m), code) is Held body && !body.Previous ? BesideBody(body, BodySettings) : null;

        // The component of `type` a body has beside it, as the code reaches it at `at`: the own body's, handed to the
        // method; or the name its Edit's block has it under, or a copy read through the World. Null, said, for a change
        // that isn't a statement of its own, for one of a body as the tick started, and for no body
        string BesideOf(ExpressionSyntax receiver, SyntaxNode at, INamedTypeSymbol type, bool changes, string noun)
        {
            if (code != null && BoundOf(receiver, code) is Bound own && IsMovedBody(own.Type))
                return code.Find(type)?.Name ?? "default";
            if (BodyNotHanded(receiver, code) is Held body)
            {
                var held = BesideBody(body, type);
                var edit = EditingOf(held);
                if (changes && edit == null)
                {
                    RefuseAt(at, held.Previous ? "PCS0528" : "PCS0533", held.Previous
                        ? BodyBefore(receiver, at)
                        : at is InvocationExpressionSyntax ? $"Call `{at}` on its own line." : $"Set `{at}` in its own statement: `{at} = ...;`");
                    return null;
                }
                int names = editNames;
                string text = ReferenceComponent(held, at);
                if (edit == null && names == editNames)
                    text = Hoisted(text, receiver, (LastName(body.Variable == null ? body.Entity : NamedBy(receiver)) ?? "other") + noun);
                return text;
            }
            // Any other: what RigidbodyOn says of it
            if (at is InvocationExpressionSyntax asked ? IsRigidbody2D(model.GetSymbolInfo(asked).Symbol?.ContainingType) : IsRigidbody2D(model.GetSymbolInfo(at).Symbol?.ContainingType))
                Rigidbody2DOn(receiver, at, changes);
            else
                RigidbodyOn(receiver, at, changes);
            return null;
        }
    }
}
