// A simulated object moved or made in plain C# (`void Update() { crate.transform.position = home; }`,
// `Instantiate(cratePrefab)`): it is done to Unity's object on this machine, and the match has no part in it. It
// compiles and runs, and may look right on the screen of the one who wrote it: a warning says so (PCS0948). In a [View]
// the same lines are refused (Identity.Views, UnityChange).
//
// Said only where the object is surely the match's, as a `SetActive`'s warning is (Identity.Active.Plain). Silent too: a
// copy that plain C# keeps or hands on, or makes under a parent (a crate shown where it would be placed, a hero on a
// menu's stand), which is made to be shown; what is taken from under its parent to be kept across scene loads
// (`DontDestroyOnLoad`, which the match does itself: Identity.Woken); and a private method that nothing names yet.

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
        const string MovedPlainId = "PCS0948";

        void PlainMoves(SyntaxNode body, CachedModel m, IMethodSymbol method)
        {
            if (IsGodotHost || MovedToPlain(method) || IsCalledView(method))
                return;
            bool? quiet = null;
            foreach (var node in body.Under<ExpressionSyntax>().Where(e => e is AssignmentExpressionSyntax || e is InvocationExpressionSyntax))
            {
                string said = node is InvocationExpressionSyntax made && CalledName(made) == "Instantiate" ? MadeAside(made, m) : MovesAside(node, m);
                if (said == null || (quiet ??= Unnamed(method) || QuietTurns(body, method, new HashSet<ISymbol>(SymbolEqualityComparer.Default))) == true || LeftOutOfRelease(node)
                    || TakesOut(node, m) && body.Under<InvocationExpressionSyntax>().Any(call => CalledName(call) == "DontDestroyOnLoad"))
                    continue;
                Report(node, MovedPlainId, said);
            }
        }

        // One still being written: not the engine's to call by its name, nor a button's in the Inspector
        bool Unnamed(IMethodSymbol method) =>
            method.MethodKind == MethodKind.Ordinary && method.DeclaredAccessibility == Accessibility.Private && !UnityMessages.Contains(method.Name) && !UsesOf(method.OriginalDefinition).Any();

        // `transform.SetParent(null)`, `transform.parent = null`
        static bool TakesOut(ExpressionSyntax node, CachedModel m) => node is AssignmentExpressionSyntax set
            ? Strip(set.Left) is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "parent" } } } && IsNull(set.Right)
            : node is InvocationExpressionSyntax call && CalledName(call) == "SetParent" && call.ArgumentList.Arguments.Count > 0 && IsNull(call.ArgumentList.Arguments[0].Expression);

        // What is said of a line that sets a place of a simulated object's Transform, or calls what moves it. Null for any other
        string MovesAside(ExpressionSyntax node, CachedModel m)
        {
            ExpressionSyntax moved;
            if (node is AssignmentExpressionSyntax set)
                moved = Strip(set.Left) is MemberAccessExpressionSyntax place && TransformPlaces.Contains(place.Name.Identifier.ValueText) ? place : null;
            else
                moved = CalledName((InvocationExpressionSyntax)node) is string called && TransformMoves.Contains(called) ? node : null;
            // (A field that is the match's own, `lid.position = ...`, is refused as any write of one: PlainWrites)
            if (moved == null || !(m.GetSymbolInfo(moved).Symbol is ISymbol member) || !IsUnity(member.ContainingType) || member.ContainingType.Name != "Transform"
                || !(ReceiverOf(moved) is ExpressionSyntax of) || node is AssignmentExpressionSyntax && m.GetSymbolInfo(Strip(of)).Symbol is IFieldSymbol || !TurnedObject(of, m, NoneTurned, out _, out _) || MayBeApart(of, m))
                return null;
            // `crate?.transform.Translate(...)` whole, of which the call is what follows the `?`
            var whole = (SyntaxNode)node.Ancestors().OfType<ConditionalAccessExpressionSyntax>().LastOrDefault(maybe => maybe.WhenNotNull.Span.End == node.Span.End && maybe.WhenNotNull.Span.Contains(node.Span)) ?? node;
            return $"`{Brief(whole)}` moves a simulated object on this machine only: the match never sees it. "
                + "Put it in a [Simulate], [On<T>] or [Command] method, or move a child that only shows (`public Transform model;`).";
        }

        // ...and of one that makes a copy of a simulated prefab and leaves it
        string MadeAside(InvocationExpressionSyntax call, CachedModel m)
        {
            if (!(m.GetSymbolInfo(call).Symbol is IMethodSymbol making) || !IsMaking(making) || call.ArgumentList.Arguments.Count == 0
                || making.Parameters.Any(p => p.Name == "parent") || !Left(call, m))
                return null;
            var given = Strip(call.ArgumentList.Arguments[0].Expression);
            var of = given is MemberAccessExpressionSyntax part && part.Name.Identifier.ValueText == "gameObject" ? Strip(part.Expression) : given;
            string what = m.GetTypeInfo(of).Type is INamedTypeSymbol type && IsIdentity(type) ? $"`{Describe(type)}` is a simulated class"
                : IsPrefabValue(given, m) ? $"simulated code spawns `{given}`" : null;
            return what == null ? null : $"`{Brief(call)}` spawns a simulated prefab ({what}) on this machine only: the match never sees it. "
                + "Put it in a [Simulate], [On<T>] or [Command] method. For a copy that only shows, keep it in a field.";
        }

        // Whether nothing is done with what a call makes: a line of its own, or a local that nothing names again
        bool Left(InvocationExpressionSyntax call, CachedModel m)
        {
            SyntaxNode value = call;
            while (value.Parent is ParenthesizedExpressionSyntax or CastExpressionSyntax)
                value = value.Parent;
            if (value.Parent is ExpressionStatementSyntax)
                return true;
            return value.Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax { Parent: { Parent: LocalDeclarationStatementSyntax } } local }
                && m.GetDeclaredSymbol(local) is ISymbol named && !UsesOf(named).Any();
        }
    }
}
