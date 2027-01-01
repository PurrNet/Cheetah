// A node found from the root of the scene the match has, in a Godot .NET game's simulated C#:
// `GetTree().CurrentScene.GetNode<Door>("Door")`, which a node that code made reaches the scene's by. Each such path is a field
// of the singleton GodotReached, which each scene's fill sets (purr_build_csharp.gd). A path from the code's own node,
// `GetNode<Door>("../Door")`, is a field of its class's component (Lowerer.Godot.Shapes.cs). GDScript's do the same
// (godot/addons/purr/build/purr_lower_node.gd).

using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        const string ReachedNamed = "GodotReached";

        INamedTypeSymbol reachedKey;

        // The key GodotReached has among a method's statics: the class of any node, which has none of its own
        INamedTypeSymbol ReachedKey => reachedKey ??= compilation.GetTypeByMetadataName("Godot.Node");

        bool IsReachedKey(INamedTypeSymbol owner) => reachedKey != null && Same(owner, reachedKey);

        readonly SortedDictionary<string, InvocationExpressionSyntax> godotReached = new SortedDictionary<string, InvocationExpressionSyntax>(StringComparer.Ordinal);

        bool GodotFromScene(InvocationExpressionSyntax call, CachedModel m) =>
            ReceiverOf(call) is ExpressionSyntax receiver && GodotTreeOf(receiver, m, out _) == GodotTree.Scene;

        bool GodotLearnReached(Facts f)
        {
            if (ReachedKey != null)
                f.Statics[reachedKey] = f.Statics.TryGetValue(reachedKey, out var had) ? Max(had, Access.Read) : Access.Read;
            return true;
        }

        string GodotReachedNode(InvocationExpressionSyntax call, IMethodSymbol method, string type)
        {
            if (code == null)
                return RefuseAt(call, "PGC0209", "Find a node of the scene in a method, not in a property, an operator or a constant.");
            if (!(GodotShapePathIn(call) is string path) || path.Length == 0 || path[0] == '/')
                return RefuseAt(call, "PGC0209", $"`{method.Name}` needs its path from the scene's root written there: `GetTree().CurrentScene.GetNode<{type}>(\"Door\")`. To choose one as the game runs, find it with `FindAll<T>()`.");
            if (!godotReached.ContainsKey(path))
                godotReached[path] = call;
            if (!code.StaticsNames.TryGetValue(ReachedKey, out var name))
            {
                code.Statics[reachedKey] = Access.Read;
                Settle();
                name = code.StaticsNames[reachedKey];
            }
            return GodotTypedNode(call, name + "." + ReachedSlot(path));
        }

        // A node found by its path as its class's, which a field of that type takes: `Entity<Door>(lever.godot_node_0)`
        string GodotTypedNode(InvocationExpressionSyntax call, string node)
        {
            var at = GodotUncast(call, false);
            var type = (model.GetSymbolInfo(call).Symbol as IMethodSymbol)?.TypeArguments.FirstOrDefault();
            if (!(type != null && IsIdentity(type)) && GodotCastTo(at.Parent, at) is ExpressionSyntax to)
                type = model.GetTypeInfo(to).Type;
            return type is INamedTypeSymbol its && IsIdentity(its) ? "Entity<" + ComponentName(its) + ">(" + node + ")" : node;
        }

        string GodotShapePathIn(InvocationExpressionSyntax call) =>
            call.ArgumentList.Arguments.Count == 1 && model.GetConstantValue(call.ArgumentList.Arguments[0].Expression) is { HasValue: true, Value: string path } ? path : null;

        // GodotReached's field for a path, as PurrLowerNode.slot has it: what a name can't have by its number
        static string ReachedSlot(string path)
        {
            var slot = new StringBuilder("at_");
            foreach (char c in path)
                if (c < 128 && char.IsLetterOrDigit(c))
                    slot.Append(c);
                else
                    slot.Append(c == '_' ? "__" : "_" + ((int)c).ToString("x") + "_");
            return slot.ToString();
        }

        void ReachedDeclaration()
        {
            if (godotReached.Count == 0)
                return;
            Into("", null);
            if (output.Length > 0)
                output.Append('\n');
            Line(0, "// The nodes of the scene the match has that code finds from its root");
            Line(0, "singleton " + ReachedNamed);
            Line(0, "{");
            foreach (var path in godotReached.Keys)
                Line(1, "Entity " + ReachedSlot(path) + "; // " + path);
            Line(0, "}");
        }

        // ...and what the build is told of them
        string ReachedKeyed(Func<string, string> path) =>
            godotReached.Count == 0 ? "" : "  \"reached\": [" + string.Join(", ", godotReached.Select(one =>
            {
                var at = one.Value.GetLocation().GetLineSpan();
                return "{ \"path\": " + Json(one.Key) + ", \"file\": " + Json(path(at.Path)) + ", \"line\": " + (at.StartLinePosition.Line + 1)
                    + ", \"type\": " + Json(GodotSought(one.Value, ModelOf(one.Value.SyntaxTree))) + " }";
            })) + "],\n";
    }
}
