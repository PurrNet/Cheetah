// What the code asks that the plain GameObjects above an object answer: those with no script or component of the match.
// Unity has an object's local place under its parent, whatever that parent is, and `transform.parent` names it. The bake
// makes such a GameObject an entity with its place where code asks for either (compiler/cli/unity_plain.inc), so the
// facts say which classes' objects are asked, and whether any object may be:
//
//   - "localPlace", "localPlaceOfAny": a place under the parent is read, set or kept (`localPosition`,
//     `SetParent(p, false)`), for which the GameObjects above that are moved, turned or sized are entities;
//   - "above", "aboveOfAny": what is above is named (`parent`, `root`), for which every GameObject above is one;
//   - "siblings", "siblingsOfAny": the place among those under the same parent is asked (`GetSiblingIndex()`), for which
//     those beside it that hold one of the match's are too.
//
// What names another object is known by its class where the C# says one (`target.transform.localPosition`, a Crate), and
// may be any object otherwise (a Transform the code keeps). A folder's C# has no scenes, and its facts say nothing here.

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
        // Whose objects are asked something: those of these classes, or any
        sealed class AskedObjects
        {
            public readonly HashSet<INamedTypeSymbol> Classes = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
            public bool Any;
        }

        readonly AskedObjects placesAsked = new AskedObjects(), linksAsked = new AskedObjects(), siblingsAsked = new AskedObjects();

        // Unity's members of a Transform that are of its place under its parent
        static readonly HashSet<string> LocalMembers = new HashSet<string>(StringComparer.Ordinal)
        {
            "localPosition", "localRotation", "localScale", "localEulerAngles", "SetLocalPositionAndRotation", "GetLocalPositionAndRotation",
        };

        // Noted where the code is written: `transform` is the Transform asked, null for the code's own
        void NoteAsked(AskedObjects asked, ExpressionSyntax transform)
        {
            if (!inProject || code == null)
                return;
            bool own = transform == null || IsSelfTransform(transform, code);
            if (!own)
            {
                var symbol = model.GetSymbolInfo(Strip(transform)).Symbol;
                // Where `t.parent` was asked, or a child of an object (`t.GetChild(0)`), every GameObject above it is an entity
                if (IsAbove(symbol) || symbol is IMethodSymbol { Name: "GetChild" } child && IsTransformType(child.ContainingType))
                    return;
            }
            var type = own ? code.Identity?.OriginalDefinition : ClassOfObject(transform);
            if (type != null && type.DeclaringSyntaxReferences.Length > 0) // (another assembly's class has its facts written there)
                asked.Classes.Add(type);
            else
                asked.Any = true;
        }

        // `t.SetParent(p, stays)`: with `stays` false, or not known to be true, `t` keeps its place under its parent
        void NoteKeptPlace(ExpressionSyntax transform, ExpressionSyntax stays)
        {
            if (stays != null && !(model.GetConstantValue(stays) is { HasValue: true, Value: true }))
                NoteAsked(placesAsked, transform);
        }

        // The facts' keys: an identity's (Identity.cs, beside `children`) and the assembly's
        string PlainKeys(INamedTypeSymbol identity)
        {
            identity = identity.OriginalDefinition;
            return (placesAsked.Classes.Contains(identity) ? "      \"localPlace\": true,\n" : "")
                + (linksAsked.Classes.Contains(identity) ? "      \"above\": true,\n" : "")
                + (siblingsAsked.Classes.Contains(identity) ? "      \"siblings\": true,\n" : "");
        }

        string PlainFacts() => (placesAsked.Any ? ",\n  \"localPlaceOfAny\": true" : "")
            + (linksAsked.Any ? ",\n  \"aboveOfAny\": true" : "")
            + (siblingsAsked.Any ? ",\n  \"siblingsOfAny\": true" : "");
    }
}
