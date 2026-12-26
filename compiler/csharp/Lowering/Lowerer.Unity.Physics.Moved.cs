// Whether the match's code moves, turns or sizes an object by its Transform, which what has physics on it follows, as
// Unity's does: a PurrRigidbody's object takes its body along, and an object under one, the colliders on it and under it.
// The build adds what does so (a physics package's "movedSource" and "partsMovedSource") to a game that does, and to no
// other.
//
// - "movesTransforms": some code of the match writes a Transform.
// - "movesOthers": ...of an object that may be any (`stick.transform.localPosition = p`, a Transform handed to a helper),
//   so any collider under a PurrRigidbody may go.
// - A class's own "movesTransform": its code writes its own object's, so a collider at or under one of its objects may.
//
// What only a View writes is what one machine shows, which no physics follows.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static readonly HashSet<string> TransformMovers = new HashSet<string>(StringComparer.Ordinal)
        {
            "position", "localPosition", "rotation", "localRotation", "eulerAngles", "localEulerAngles", "localScale", "right", "up", "forward",
        };

        HashSet<ISymbol> movesOwn; // The classes whose code writes their own object's Transform...
        bool movesOthers;          // ...and whether any writes another's

        HashSet<ISymbol> MovesOwn()
        {
            if (movesOwn != null)
                return movesOwn;
            movesOwn = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
            if (IsGodotHost)
                return movesOwn;
            foreach (var f in facts.Values.Where(f => f.Match && f.Code != null))
            {
                foreach (var node in Seen(f))
                {
                    if (!TransformWritten(node, f, out var of))
                        continue;
                    if (f.Identity != null && (of == null || IsSelfTransform(of, f)))
                        movesOwn.Add(f.Identity.OriginalDefinition);
                    else
                        movesOthers = true;
                }
            }
            return movesOwn;
        }

        // Whether `node` writes a Transform's place, turn or size: a set of one of its members, or a call that is one
        // (`transform.Rotate(...)`), of the Transform `of` names
        static bool TransformWritten(SyntaxNode node, Facts f, out ExpressionSyntax of)
        {
            of = null;
            if (node is InvocationExpressionSyntax call)
            {
                of = ReceiverOf(call);
                return f.Model.GetSymbolInfo(call).Symbol is IMethodSymbol method && TransformWrites.Contains(method.Name) && IsUnityTransform(method.ContainingType);
            }
            if (!(node is IdentifierNameSyntax name) || !TransformMovers.Contains(name.Identifier.ValueText))
                return false;
            var at = name.Parent is MemberAccessExpressionSyntax m && m.Name == name ? (ExpressionSyntax)m
                : name.Parent is MemberBindingExpressionSyntax b && b.Name == name ? b : name;
            of = ReceiverOf(at);
            return IsWritten(at) && f.Model.GetSymbolInfo(at).Symbol is IPropertySymbol property && IsUnityTransform(property.ContainingType);
        }

        static bool IsUnityTransform(INamedTypeSymbol type) => type != null && type.Name == "Transform" && IsUnity(type);

        // The assembly's facts' lines, and a class's (Identity)
        string MovedFacts()
        {
            bool own = MovesOwn().Count > 0;
            return (own || movesOthers ? ",\n  \"movesTransforms\": true" : "") + (movesOthers ? ",\n  \"movesOthers\": true" : "");
        }

        string MovedKey(INamedTypeSymbol identity) => MovesOwn().Contains(identity.OriginalDefinition) ? "      \"movesTransform\": true,\n" : "";
    }
}
