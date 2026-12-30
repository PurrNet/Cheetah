// A Godot Callable of a method that adds a node, called once the frame ends, read as the deferred call it is:
//
//     new Callable(this, MethodName.AddChild).CallDeferred(node);     this.CallDeferred(MethodName.AddChild, node);
//     new Callable(holder, "add_sibling").CallDeferred(node);         holder.CallDeferred("add_sibling", node);

using System.Collections.Generic;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        static SentMessages CallablesAsCalls(Reading reading)
        {
            var rewrites = new Dictionary<SyntaxTree, List<Rewrite>>();
            Lowerer planner = null;
            foreach (var tree in reading.Compilation.SyntaxTrees)
            {
                if (IsShownTree(tree) || !MayHave(tree, "Callable") || !MayHave(tree, "CallDeferred"))
                    continue;
                foreach (var call in tree.All<InvocationExpressionSyntax>())
                {
                    if (!(call.Expression is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "CallDeferred" } } name, Expression: ObjectCreationExpressionSyntax { Initializer: null, ArgumentList: { Arguments: { Count: 2 } of } } made })
                        || GodotAddsNamed(of[1].Expression) == null || !reading.MayRun(call))
                        continue;
                    planner ??= reading.Planner();
                    if (!(planner.ModelOf(tree).GetTypeInfo(made).Type is INamedTypeSymbol { Name: "Callable" } type) || !IsGodot(type))
                        continue;
                    var written = new Rewrite(call.Span);
                    bool plain = Strip(of[0].Expression) is ThisExpressionSyntax or IdentifierNameSyntax or MemberAccessExpressionSyntax or InvocationExpressionSyntax or ElementAccessExpressionSyntax;
                    written.Write(plain ? "" : "(").Copy(of[0].Expression.Span).Write(plain ? "." : ").").Copy(name.Span).Write("(").Copy(of[1].Expression.Span);
                    if (call.ArgumentList.Arguments.Count > 0)
                        written.Write(", ").Copy(call.ArgumentList.Arguments.Span);
                    Add(rewrites, tree, written.Write(")"));
                }
            }
            return Rewritten(reading.Compilation, rewrites, reading.Cancel);
        }
    }
}
