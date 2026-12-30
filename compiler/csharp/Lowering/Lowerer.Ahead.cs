// What a statement puts before itself: a loop, for a chain of LINQ (Lowerer.Linq.cs), and a local, for what may be
// missing where no typed place takes it (Lowerer.Maybe.cs).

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
        // A statement's line as `lower` writes it; `before` is given the lines that go before it. `root` is what is
        // lowered: a statement's expression, a declaration, an `if`'s condition.
        string WithAhead(SyntaxNode root, List<string> before, Func<string> lower)
        {
            var outerAhead = ahead;
            var outerIn = aheadIn;
            var outerMade = aheadMade;
            ahead = new List<string>();
            aheadMade = new HashSet<SyntaxNode>();
            aheadIn = root;
            // (What is written inside another statement keeps its locals before that one)
            bool keeps = code != null && keptIn == null;
            if (keeps)
            {
                keptFirst = new List<string>();
                keptIn = root;
            }
            try
            {
                return lower();
            }
            finally
            {
                before.AddRange(ahead);
                if (keeps)
                {
                    before.AddRange(keptFirst);
                    keptFirst = null;
                    keptIn = null;
                }
                ahead = outerAhead;
                aheadIn = outerIn;
                aheadMade = outerMade;
            }
        }

        // What a Godot node says of the nodes around it
        static readonly HashSet<string> GodotTreeReads = new HashSet<string>(StringComparer.Ordinal) { "GetParent", "GetChild", "GetChildCount", "GetNode", "GetNodeOrNull", "GetTree", "IsInGroup", "IsInsideTree" };

        // Whether nothing in a statement can change what it reads through the World: its calls only read, and it
        // assigns at its top alone.
        bool OnlyReads(SyntaxNode root)
        {
            foreach (var node in root.DescendantNodesAndSelf())
            {
                switch (node)
                {
                    // The statement's own assignment writes after all of it is read; one inside it may not
                    case AssignmentExpressionSyntax _:
                    case PrefixUnaryExpressionSyntax up when up.IsKind(SyntaxKind.PreIncrementExpression) || up.IsKind(SyntaxKind.PreDecrementExpression):
                    case PostfixUnaryExpressionSyntax down when down.IsKind(SyntaxKind.PostIncrementExpression) || down.IsKind(SyntaxKind.PostDecrementExpression):
                        if (node != root)
                            return false;
                        break;
                    case AwaitExpressionSyntax _:
                    case AnonymousFunctionExpressionSyntax _:
                        return false;
                    case ArgumentSyntax argument when !argument.RefKindKeyword.IsKind(SyntaxKind.None) && !argument.RefKindKeyword.IsKind(SyntaxKind.InKeyword):
                        return false;
                    case InvocationExpressionSyntax call:
                    {
                        if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                            return false;
                        if (IsQuiet(method))
                            break;
                        if (IsUnity(method.ContainingType) && method.ContainingType.Name == "Transform" && !TransformWrites.Contains(method.Name))
                            break;
                        if (IsGodot(method.ContainingType) && method.ContainingType.Name == "Node" && GodotTreeReads.Contains(method.Name))
                            break;
                        // A log writes nothing the simulation reads
                        if (method.ContainingType.Name == "Debug" && method.Name.StartsWith("Log", StringComparison.Ordinal)
                            && (IsUnity(method.ContainingType) || IsApiSpace(method.ContainingType.ContainingNamespace)))
                            break;
                        // A method of the game's that changes nothing it is handed
                        var original = (method.ReducedFrom ?? method).OriginalDefinition;
                        if (original.DeclaringSyntaxReferences.Length == 0 || IsGenerated(original) || !(Known(original) is Facts callee))
                            return false;
                        if (callee.World == Access.Write || callee.Transform == Access.Write || callee.Self != null && callee.Self.Use == Access.Write
                            || callee.Components.Any(b => b.Use == Access.Write) || callee.Entity || callee.Alters)
                            return false;
                        break;
                    }
                }
            }
            return true;
        }
    }
}
