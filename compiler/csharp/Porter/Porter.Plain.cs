// A click asked of the server: a message of a class one object of which is the whole match's (a singleton, `instance =
// this;`), which reads this machine's devices and changes the match only by calls of its class's own methods when a key
// or a button goes down, is kept plain C# and the methods it calls are made commands, handed what the click gave
// (`TryBuildAt(hit.point)`). Marked [Simulate] instead, it would read the devices of the player who owns the object, and
// nobody owns an object that is one for the match: every machine would follow the host's clicks alone. A command is
// sent by the player who clicked.

using System;
using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp.Porting
{
    public static partial class Porter
    {
        // A device read on its edge: what is true in the one frame a key or a button goes down or up
        static readonly HashSet<string> EdgeMethods = new HashSet<string>(StringComparer.Ordinal)
        {
            "GetKeyDown", "GetKeyUp", "GetMouseButtonDown", "GetMouseButtonUp", "GetButtonDown", "GetButtonUp",
        };

        static readonly HashSet<string> EdgeProperties = new HashSet<string>(StringComparer.Ordinal) { "wasPressedThisFrame", "wasReleasedThisFrame" };

        // Unity's classes whose calls a message kept plain may make: what reads a device, the screen, a camera, the
        // physics' queries, math and the log; nothing that makes, destroys or changes an object
        static readonly HashSet<string> PlainReads = new HashSet<string>(StringComparer.Ordinal)
        {
            "Input", "Camera", "Physics", "Physics2D", "Debug", "Mathf", "Vector2", "Vector3", "Vector2Int", "Vector3Int", "Quaternion", "Screen", "Time",
            "LayerMask", "Ray", "Ray2D", "RaycastHit", "RaycastHit2D", "Plane", "Bounds", "Rect",
        };

        static void KeptPlain(PortPlan plan, PortText file, ClassDeclarationSyntax type, INamedTypeSymbol symbol, Compilation compilation, Dictionary<string, string> plainRefused)
        {
            var model = compilation.GetSemanticModel(type.SyntaxTree);
            var single = Singleton(type, symbol, model);
            if (single == null)
                return;
            foreach (var method in type.Members.OfType<MethodDeclarationSyntax>())
            {
                string name = method.Identifier.ValueText;
                if (Lowerer.MarkFor(name) != "Simulate" || method.ParameterList.Parameters.Count > 0 || method.Body == null && method.ExpressionBody == null
                    || method.Modifiers.Any(SyntaxKind.StaticKeyword) || method.Modifiers.Any(SyntaxKind.OverrideKeyword) || method.Modifiers.Any(SyntaxKind.AbstractKeyword)
                    || method.AttributeLists.SelectMany(l => l.Attributes).Any())
                    continue;
                string key = PortPlan.Key(file, symbol.Name) + "." + name;
                if (plainRefused.ContainsKey(key) || !(AsksOnEdges(method, symbol, model, compilation) is List<string> calls))
                    continue;
                string device = Device(method);
                plan.PlainMessages[key] = ($"it reads this player's {device}, but `{symbol.Name}` is one object shared by the match ({single}). Its changes go to the server through {string.Join(" and ", calls.Select(c => $"`{c}`"))}.", calls, device);
            }
        }

        // What a message reads on its edges, said: "mouse", "keyboard", "mouse and keyboard", "buttons"
        static string Device(MethodDeclarationSyntax method)
        {
            var names = method.DescendantNodes().OfType<SimpleNameSyntax>().Select(n => n.Identifier.ValueText).ToList();
            bool mouse = names.Any(n => n.StartsWith("GetMouseButton", StringComparison.Ordinal) || n == "Mouse");
            bool keys = names.Any(n => n == "GetKeyDown" || n == "GetKeyUp" || n == "Keyboard");
            return mouse && keys ? "mouse and keyboard" : mouse ? "mouse" : keys ? "keyboard" : "buttons";
        }

        // How the class keeps its one object: `instance = this` (line 21), or null where it keeps none in a static of its own type
        static string Singleton(ClassDeclarationSyntax type, INamedTypeSymbol symbol, SemanticModel model)
        {
            foreach (var assignment in type.DescendantNodes().OfType<AssignmentExpressionSyntax>().Where(a => a.IsKind(SyntaxKind.SimpleAssignmentExpression)))
            {
                if (!(assignment.Right is ThisExpressionSyntax))
                    continue;
                var target = model.GetSymbolInfo(assignment.Left).Symbol;
                var held = (target as IFieldSymbol)?.Type ?? (target as IPropertySymbol)?.Type;
                if (target != null && target.IsStatic && SymbolEqualityComparer.Default.Equals(target.ContainingType, symbol) && SymbolEqualityComparer.Default.Equals(held, symbol))
                    return $"`{assignment.WithoutTrivia()}`, line {assignment.GetLocation().GetLineSpan().StartLinePosition.Line + 1}";
            }
            return null;
        }

        // The methods of its class a message calls on a device's edge, where that is all it changes: each call a line
        // of its own under an `if` that reads a key or a button going down or up, of a method nothing else in the
        // scripts calls; what the message writes is its locals; what else it calls reads Unity (PlainReads). Null where
        // anything else is so
        static List<string> AsksOnEdges(MethodDeclarationSyntax method, INamedTypeSymbol self, SemanticModel model, Compilation compilation)
        {
            var calls = new List<string>();
            SyntaxNode body = (SyntaxNode)method.Body ?? method.ExpressionBody;
            foreach (var node in body.DescendantNodesAndSelf())
            {
                if (node is AnonymousFunctionExpressionSyntax || node is LocalFunctionStatementSyntax)
                    return null;
                ExpressionSyntax written = node switch
                {
                    AssignmentExpressionSyntax assignment => assignment.Left,
                    PrefixUnaryExpressionSyntax unary when unary.IsKind(SyntaxKind.PreIncrementExpression) || unary.IsKind(SyntaxKind.PreDecrementExpression) => unary.Operand,
                    PostfixUnaryExpressionSyntax unary when unary.IsKind(SyntaxKind.PostIncrementExpression) || unary.IsKind(SyntaxKind.PostDecrementExpression) => unary.Operand,
                    ArgumentSyntax argument when !argument.RefKindKeyword.IsKind(SyntaxKind.None) => argument.Expression,
                    _ => null,
                };
                if (written is DeclarationExpressionSyntax)
                    continue;
                if (written != null && !(model.GetSymbolInfo(written).Symbol is ILocalSymbol))
                    return null;
                if (!(node is InvocationExpressionSyntax call))
                    continue;
                if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol target))
                    return null;
                if (SymbolEqualityComparer.Default.Equals(target.ContainingType, self))
                {
                    if (target.IsStatic || target.MethodKind != MethodKind.Ordinary || Lowerer.MarkFor(target.Name) != null || target.DeclaringSyntaxReferences.Length != 1
                        || !(call.Parent is ExpressionStatementSyntax) || !OnEdge(call, body, model) || CalledElsewhere(target, method, compilation))
                        return null;
                    if (!calls.Contains(target.Name))
                        calls.Add(target.Name);
                    continue;
                }
                string space = target.ContainingNamespace?.ToDisplayString() ?? "";
                if (!(space == "UnityEngine" && PlainReads.Contains(target.ContainingType?.Name ?? "") || space.StartsWith("UnityEngine.InputSystem", StringComparison.Ordinal)))
                    return null;
            }
            return calls.Count > 0 ? calls : null;
        }

        // Whether a call is under an `if` that reads a key or a button going down or up
        static bool OnEdge(SyntaxNode call, SyntaxNode body, SemanticModel model)
        {
            for (var up = call.Parent; up != null && up != body; up = up.Parent)
                if (up is IfStatementSyntax test && test.Statement.Span.Contains(call.Span) && test.Condition.DescendantNodesAndSelf().Any(n => IsEdge(n, model)))
                    return true;
            return false;
        }

        static bool IsEdge(SyntaxNode node, SemanticModel model)
        {
            var symbol = node is InvocationExpressionSyntax || node is MemberAccessExpressionSyntax ? model.GetSymbolInfo(node).Symbol : null;
            string space = symbol?.ContainingNamespace?.ToDisplayString() ?? "";
            if (symbol is IMethodSymbol method)
                return space == "UnityEngine" && method.ContainingType?.Name == "Input" && EdgeMethods.Contains(method.Name);
            return symbol is IPropertySymbol property && space.StartsWith("UnityEngine.InputSystem", StringComparison.Ordinal) && EdgeProperties.Contains(property.Name);
        }

        // Whether code other than the message calls the method, or hands it on: then it isn't the message's alone to ask
        static bool CalledElsewhere(IMethodSymbol target, MethodDeclarationSyntax message, Compilation compilation)
        {
            foreach (var tree in compilation.SyntaxTrees)
            {
                var model = compilation.GetSemanticModel(tree);
                foreach (var name in tree.GetRoot().DescendantNodes().OfType<SimpleNameSyntax>().Where(n => n.Identifier.ValueText == target.Name))
                {
                    if (message.Span.Contains(name.Span) && name.SyntaxTree == message.SyntaxTree)
                        continue;
                    var info = model.GetSymbolInfo(name);
                    if ((info.Symbol ?? info.CandidateSymbols.FirstOrDefault()) is IMethodSymbol named && SymbolEqualityComparer.Default.Equals(named.OriginalDefinition, target.OriginalDefinition))
                        return true;
                }
            }
            return false;
        }
    }
}
