// Unity's own Rigidbody, Rigidbody2D, joints and WheelCollider in simulated code: what Unity's physics moves, which the
// match doesn't have. The match's are the package's own of their names (PurrRigidbody, PurrHingeJoint: Unity.Physics,
// TwinOf), and nothing makes one of Unity's into one of them. A line that names one of Unity's, or reaches one through
// a member of Unity's that hands one back (`collision.rigidbody`, `hit.rigidbody`, `other.attachedRigidbody`), is
// refused with the line to write: once a line, and a local, a parameter or a field of one where it is declared, never
// again where it is used. This machine's own code (a View's) is plain C#, which the lowering doesn't read.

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
        // Unity's own body, joint or wheel that a type is, or that a list, an array or a map of them holds: null for any other
        static INamedTypeSymbol UnitysOwn(ITypeSymbol type)
        {
            if (type is IArrayTypeSymbol array)
                return UnitysOwn(array.ElementType);
            if (!(type is INamedTypeSymbol named))
                return null;
            for (var t = named; t != null; t = t.BaseType)
                if ((t.Name == "Rigidbody" || t.Name == "Rigidbody2D" || t.Name == "Joint" || t.Name == "Joint2D" || t.Name == "WheelCollider") && IsUnity(t))
                    return named;
            foreach (var held in named.TypeArguments)
                if (UnitysOwn(held) is INamedTypeSymbol own)
                    return own;
            return null;
        }

        // What is said of one, with the package's own that the match has in its place
        static string UnitysOwnWords(INamedTypeSymbol type)
        {
            string name = type.Name;
            if (name == "Rigidbody" || name == "Rigidbody2D" || Twins.Contains(name) || Twins2D.Contains(name))
                return $"`{name}` isn't simulated. Use `Purr{name}`: right-click the object and choose PurrNet Cheetah > Make Bodies Simulated.";
            return $"`{name}` has no simulated version. Use one of these: {string.Join(", ", (name.EndsWith("2D", StringComparison.Ordinal) ? Twins2D : Twins).Where(kind => kind.Contains("Joint") && !kind.StartsWith("Joint", StringComparison.Ordinal) && !kind.StartsWith("Anchored", StringComparison.Ordinal)).Select(kind => "Purr" + kind))}.";
        }

        // What is said of a member of Unity's that hands back one of Unity's bodies, with the line that gives the match's:
        // null for any other member
        static string UnitysOwnMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            var owner = symbol?.ContainingType;
            if (owner == null || !(symbol is IPropertySymbol) || !IsUnity(owner))
                return null;
            bool flat = owner.Name.EndsWith("2D", StringComparison.Ordinal);
            string on = m.Expression.ToString(), unity = flat ? "Rigidbody2D" : "Rigidbody", purr = "Purr" + unity, what;
            string key = owner.Name + "." + symbol.Name;
            switch (key)
            {
                case "Collision.rigidbody":
                case "Collision.body":
                case "Collision2D.rigidbody":
                    what = $"{on}.gameObject.GetComponent<{purr}>()";
                    break;
                case "RaycastHit.rigidbody":
                case "RaycastHit2D.rigidbody":
                    what = $"{on}.transform.GetComponent<{purr}>()";
                    break;
                case "Collider.attachedRigidbody":
                case "Collider2D.attachedRigidbody":
                    what = $"{on}.GetComponentInParent<{purr}>()";
                    break;
                case "ContactPoint2D.rigidbody":
                    what = $"{on}.collider.GetComponentInParent<{purr}>()";
                    break;
                default:
                    // This entity's own, which a touch names too (`collision.otherRigidbody`)
                    return TouchRefused.TryGetValue(key, out var why) || TouchRefused2D.TryGetValue(key, out why) ? $"`{key}` {why}" : null;
            }
            return $"`{m}` isn't simulated. Use `{what}`.";
        }

        // The lines one has been refused on: said once a line, whatever else of the line reaches one
        readonly HashSet<string> ownLines = new HashSet<string>(StringComparer.Ordinal);

        string OwnRefused(SyntaxNode at, string id, string message)
        {
            var span = at.GetLocation().GetLineSpan();
            if (ownLines.Add(span.Path + ":" + span.StartLinePosition.Line.ToString(System.Globalization.CultureInfo.InvariantCulture)))
                RefuseAt(at, id, message);
            return "default";
        }

        // A type of Unity's own named where a value is declared (`Rigidbody body;`, a parameter, what a method gives)
        void OwnTypeRefused(SyntaxNode at, INamedTypeSymbol own)
        {
            if (at != null)
                OwnRefused(at, "PCS0533", UnitysOwnWords(own));
            else
                Report(Location.None, "PCS0533", UnitysOwnWords(own));
        }

        // Where the game's code declares a local, a parameter, a field, a property or a method that is one: the place it
        // is said at, whichever line uses it. Null for what Unity or the package declares, and for a member of a class
        // the simulation doesn't keep (a MonoBehaviour that is no SimulatedIdentity, which is refused as what it is)
        static SyntaxNode OwnDeclared(ISymbol symbol)
        {
            switch (symbol)
            {
                case ILocalSymbol _:
                case IParameterSymbol _:
                    break;
                case IMethodSymbol method when method.MethodKind != MethodKind.Ordinary || method.OriginalDefinition.ReturnType is ITypeParameterSymbol:
                    return null;
                case IFieldSymbol _:
                case IPropertySymbol _:
                case IMethodSymbol _:
                    string space = symbol.ContainingNamespace?.ToDisplayString() ?? "";
                    if (symbol.ContainingType == null || IsUnityObject(symbol.ContainingType) || space.StartsWith("Unity", StringComparison.Ordinal) || space.StartsWith("PurrNet.Cheetah", StringComparison.Ordinal))
                        return null;
                    break;
                default:
                    return null;
            }
            switch (symbol.OriginalDefinition.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax())
            {
                case MethodDeclarationSyntax method: return method.ReturnType;
                case PropertyDeclarationSyntax property: return property.Type;
                case ForEachStatementSyntax loop: return loop.Type;
                case SyntaxNode declared: return declared;
            }
            return null;
        }

        // What an expression is reached through, where that may be one of them: `rb` of `rb.mass`, of `rb.AddForce(push)`,
        // of `rb?.mass` and of `rb.mass = 2`; `bodies` of `bodies[0]`
        static ExpressionSyntax OwnReached(ExpressionSyntax e)
        {
            switch (Strip(e))
            {
                case MemberAccessExpressionSyntax member: return member.Expression;
                case InvocationExpressionSyntax call: return ReceiverOf(call);
                case MemberBindingExpressionSyntax binding: return ReceiverOf(binding);
                case ConditionalAccessExpressionSyntax maybe: return maybe.Expression;
                case ElementAccessExpressionSyntax element: return element.Expression;
                case AssignmentExpressionSyntax set: return set.Left;
                case CastExpressionSyntax cast: return cast.Expression;
            }
            return null;
        }

        // What a test is of: the two sides of `rb == null` and of `rb != null`, `rb` of `rb is null` and of `!rb`
        static IEnumerable<ExpressionSyntax> OwnTested(ExpressionSyntax e)
        {
            switch (e)
            {
                case BinaryExpressionSyntax test when test.IsKind(SyntaxKind.EqualsExpression) || test.IsKind(SyntaxKind.NotEqualsExpression):
                    return new[] { Strip(test.Left), Strip(test.Right) };
                case IsPatternExpressionSyntax pattern:
                    return new[] { Strip(pattern.Expression) };
                case PrefixUnaryExpressionSyntax not when not.IsKind(SyntaxKind.LogicalNotExpression):
                    return new[] { Strip(not.Operand) };
            }
            return Array.Empty<ExpressionSyntax>();
        }

        // An expression that is one of Unity's own bodies or joints, or reaches into one (`rb.mass`, `rb.AddForce(push)`,
        // `bodies.Count`), refused: `default`. Null for any other
        string UnitysOwnRefused(ExpressionSyntax e, ITypeSymbol type)
        {
            if (e is TypeOfExpressionSyntax named)
                return UnitysOwn(model.GetTypeInfo(named.Type).Type) is INamedTypeSymbol asked ? OwnRefused(e, "PCS0533", UnitysOwnWords(asked)) : null;
            // A test of one (`rb != null`, `rb is null`, `!rb`), said as the one it tests is
            foreach (var tested in OwnTested(e))
                if (model.GetTypeInfo(tested).Type is ITypeSymbol of && UnitysOwn(of) != null)
                    return UnitysOwnRefused(tested, of);
            ExpressionSyntax at = UnitysOwn(type) != null ? e : null;
            // The innermost of them: what is said is said of where the code first has one
            for (var inner = OwnReached(e); inner != null; inner = OwnReached(inner))
                if (UnitysOwn(model.GetTypeInfo(inner).Type) != null)
                    at = inner;
            if (at == null)
                return null;
            at = Strip(at);
            var symbol = model.GetSymbolInfo(at).Symbol;
            if (symbol is ITypeSymbol)
                return null;
            var own = UnitysOwn(model.GetTypeInfo(at).Type);
            if (symbol != null && OwnDeclared(symbol) is SyntaxNode declared)
                return OwnRefused(declared, "PCS0533", UnitysOwnWords(own));
            // (`controller.attachedRigidbody`: a Collider's member, which a CharacterController has none of: Unity.Controller)
            if (at is MemberAccessExpressionSyntax through && symbol?.ContainingType?.Name == "Collider" && IsCharacterController(model.GetTypeInfo(through.Expression).Type))
                return OwnRefused(at, "PCS0533", ControllerAsColliderWords(symbol.Name));
            if (at is MemberAccessExpressionSyntax member && UnitysOwnMember(member, symbol) is string handed)
                return OwnRefused(at, "PCS0533", handed);
            // `GetComponent<Rigidbody>()` and its family: no component of the simulation's (as NotAComponent says it)
            bool component = symbol is IMethodSymbol method && method.TypeArguments.Length == 1 && UnitysOwn(method.TypeArguments[0]) != null
                             && (ApiOf(method) != Api.None || method.Name.StartsWith("GetComponent", StringComparison.Ordinal));
            return OwnRefused(at, component ? "PCS0510" : "PCS0533", UnitysOwnWords(own));
        }
    }
}
