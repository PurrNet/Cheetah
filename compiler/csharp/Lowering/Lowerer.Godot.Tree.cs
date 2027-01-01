// The nodes of Godot's tree that the match has no entity of, as what simulated C# adds a node to: `GetTree().Root`,
// `GetTree().CurrentScene`, and the `Owner` of a node (`GetOwner()`), written there or kept in a local
// (`var world = GetTree().CurrentScene;`). As GDScript's are (godot/addons/purr/build/purr_lower_ctx.gd, _added_in_tree):
//
//   GetTree().Root.AddChild(node)          at the top of the scene, and kept when the scene changes: `Godot.KeepMade(node)`
//   GetTree().CurrentScene.AddChild(node)  at the top of the scene the match has: `Godot.Levels.Join(node, loadedScenes)`, for
//                                          what makes it may be kept, and so in no scene
//   Owner.AddChild(node)                   under the root of the scene that this node was placed in: `Godot.PutOwned(world, node, this)`
//   Owner.AddSibling(node)                 beside that root, `Godot.PutBesideOwner(world, node, this)`, and kept when the scene changes
//                                          where it's the scene's own: `Godot.KeepBesideOwner(world, node, this)`
//
// A game that never changes the scene needs neither of the first two: the top of the scene is where a Spawn puts a node.

using System.Collections.Generic;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // (`Tree`: `GetTree()` itself, which a local may name too)
        enum GodotTree : byte { None, Tree, Root, Scene, Owner }

        // How a call adds a node, "AddChild" or "AddSibling": as itself, or once Godot's frame ends, which is when the match adds
        // any (`CallDeferred(Node.MethodName.AddChild, node)`, `CallDeferred("add_child", node)`). null for another call
        static string GodotAddsBy(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!(method.Name is "AddSibling" or "AddChild" or "CallDeferred") || !IsGodot(method.ContainingType))
                return null;
            var given = call.ArgumentList.Arguments;
            if (method.Name != "CallDeferred")
                return method.Parameters.Length > 0 ? method.Name : null;
            return given.Count < 2 ? null : GodotAddsNamed(given[0].Expression);
        }

        // Which of the two a method's name is, null for another's
        static string GodotAddsNamed(ExpressionSyntax name) => Strip(name) switch
        {
            LiteralExpressionSyntax { Token: { ValueText: "add_child" } } => "AddChild",
            LiteralExpressionSyntax { Token: { ValueText: "add_sibling" } } => "AddSibling",
            MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "AddChild" or "AddSibling" } } its } of when LastName(of.Expression) == "MethodName" => its.Identifier.ValueText,
            _ => null,
        };

        // The call that `Callable.From(() => AddChild(node)).CallDeferred()` makes then. null for any other expression
        static InvocationExpressionSyntax GodotLater(SyntaxNode line) =>
            line is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "CallDeferred" } }, Expression: InvocationExpressionSyntax from }, ArgumentList: { Arguments: { Count: 0 } } }
            && CalledName(from) == "From" && LastName(ReceiverOf(from)) == "Callable" && from.ArgumentList.Arguments.Count == 1
            && from.ArgumentList.Arguments[0].Expression is ParenthesizedLambdaExpressionSyntax { ParameterList: { Parameters: { Count: 0 } } } later
            && (later.ExpressionBody ?? (later.Block?.Statements.Count == 1 ? (later.Block.Statements[0] as ExpressionStatementSyntax)?.Expression : null)) is InvocationExpressionSyntax call
            && CalledName(call) is "AddChild" or "AddSibling" ? call : null;

        // Whether an expression is what is around that call
        static bool GodotAroundLater(ExpressionSyntax e) => e is InvocationExpressionSyntax or ParenthesizedLambdaExpressionSyntax
            && e.AncestorsAndSelf().TakeWhile(at => !(at is StatementSyntax)).Any(at => GodotLater(at) is InvocationExpressionSyntax call && !call.Span.Contains(e.Span));

        // Which of the tree's nodes an expression is. `of`: the node whose owner it is, null for the code's own
        GodotTree GodotTreeOf(ExpressionSyntax e, CachedModel m, out ExpressionSyntax of)
        {
            of = null;
            if (!IsGodotHost || e == null)
                return GodotTree.None;
            e = Uncast(e);
            if (!(e is IdentifierNameSyntax || e is MemberAccessExpressionSyntax || e is InvocationExpressionSyntax))
                return GodotTree.None;
            switch (m.GetSymbolInfo(e).Symbol)
            {
                case ILocalSymbol local:
                    return GodotTreeKept(local, m) is ExpressionSyntax kept ? GodotTreeOf(kept, m, out of) : GodotTree.None;
                case IPropertySymbol { Name: "Root" or "CurrentScene", ContainingType: { Name: "SceneTree" } tree } its when IsGodot(tree):
                    return its.Name == "Root" ? GodotTree.Root : GodotTree.Scene;
                case IPropertySymbol { Name: "Owner", ContainingType: { Name: "Node" } node } when IsGodot(node):
                case IMethodSymbol { Name: "GetOwner" or "GetOwnerOrNull", ContainingType: { Name: "Node" } asked } when IsGodot(asked):
                    of = ReceiverOf(e);
                    return GodotTree.Owner;
                case IMethodSymbol { Name: "GetTree", ContainingType: { Name: "Node" } any } when IsGodot(any):
                    return GodotTree.Tree;
            }
            return GodotTree.None;
        }

        readonly Dictionary<ISymbol, ExpressionSyntax> godotTreeKept = new Dictionary<ISymbol, ExpressionSyntax>(SymbolEqualityComparer.Default);

        // What a local names all through, where that is one of those and the code uses it only as the match has it. null for any other
        ExpressionSyntax GodotTreeKept(ILocalSymbol local, CachedModel m)
        {
            if (godotTreeKept.TryGetValue(local, out var known))
                return known;
            godotTreeKept[local] = null;
            if (!(local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Initializer: { Value: var value }, Parent: { Parent: LocalDeclarationStatementSyntax line } } declared)
                || line.Declaration.Variables.Count != 1 || GodotTreeOf(value, m, out var of) is var tree && (tree == GodotTree.None || tree == GodotTree.Owner && of != null && !(Strip(of) is ThisExpressionSyntax)))
                return null;
            foreach (var name in declared.FirstAncestorOrSelf<MemberDeclarationSyntax>().DescendantNodes().OfType<IdentifierNameSyntax>())
                if (name.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(name).Symbol, local) && !GodotAddsTo(name, m) && !(tree switch
                {
                    GodotTree.Tree => WithCasts(name) is var whole && whole.Parent is MemberAccessExpressionSyntax on && on.Expression == whole,
                    GodotTree.Root => WithCasts(name).Parent is ArgumentSyntax { Parent: { Parent: InvocationExpressionSyntax keeps } } && CalledName(keeps) == "Reparent",
                    GodotTree.Scene => GodotReadsScene(name) || GodotFindsFrom(name),
                    _ => false,
                }))
                    return null;
            return godotTreeKept[local] = value;
        }

        // Whether an expression is only what a call adds a node to
        static bool GodotAddsTo(ExpressionSyntax e, CachedModel m) => GodotAddsToBy(e, m) != null;

        static string GodotAddsToBy(ExpressionSyntax e, CachedModel m)
        {
            var whole = WithCasts(e);
            var call = whole.Parent switch
            {
                MemberAccessExpressionSyntax on when on.Expression == whole => on.Parent as InvocationExpressionSyntax,
                ConditionalAccessExpressionSyntax maybe when maybe.Expression == whole => maybe.WhenNotNull as InvocationExpressionSyntax,
                _ => null,
            };
            return call != null && m.GetSymbolInfo(call).Symbol is IMethodSymbol method ? GodotAddsBy(call, method) : null;
        }

        // `GetTree().CurrentScene.Name` and `.SceneFilePath`, of the scene (Godot.Scenes)
        static bool GodotReadsScene(ExpressionSyntax scene) =>
            WithCasts(scene) is var whole && whole.Parent is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "SceneFilePath" or "Name" } } } read && read.Expression == whole && !(read.Parent is InvocationExpressionSyntax);

        // `GetTree().CurrentScene.GetNode<Door>("Door")`
        static bool GodotFindsFrom(ExpressionSyntax scene) =>
            WithCasts(scene) is var whole && whole.Parent is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "GetNode" or "GetNodeOrNull" } } } find && find.Expression == whole && find.Parent is InvocationExpressionSyntax;

        // Whether the match's scenes are asked which one that is: `scene`, or a local that names it
        bool GodotAsksScene(ExpressionSyntax scene, ISymbol symbol, CachedModel m)
        {
            if (symbol is ILocalSymbol ? GodotTreeOf(scene, m, out _) != GodotTree.Scene : !IsGodotCurrentScene(symbol))
                return false;
            if (GodotFindsFrom(scene))   // (the scene's fill says which node: Godot.Found)
                return false;
            return GodotReadsScene(scene) || (GodotAddsToBy(scene, m) is string adds ? GodotKeepsAny && adds == "AddChild" : !GodotTreeUsed(scene, m));
        }

        // Whether an expression is one of the tree's nodes where a node is added to it, or where a local is given it for that
        bool GodotTreeUsed(ExpressionSyntax e, CachedModel m) =>
            GodotTreeOf(e, m, out var of) is var tree && tree != GodotTree.None && (GodotAddsTo(e, m) || tree == GodotTree.Scene && GodotReadsScene(e)
                || WithCasts(e).Parent is EqualsValueClauseSyntax { Parent: VariableDeclaratorSyntax declared } && m.GetDeclaredSymbol(declared) is ILocalSymbol local && GodotTreeKept(local, m) != null);

        // `var world = GetTree().CurrentScene;`: nothing of the match's, as each line that adds to it says where that is
        bool GodotTreeLine(StatementSyntax line) =>
            line is LocalDeclarationStatementSyntax { Declaration: { Variables: { Count: 1 } names } } && model.GetDeclaredSymbol(names[0]) is ILocalSymbol local && GodotTreeKept(local, model) != null;

        bool? godotChangesScene, godotKeepsAny;

        // Whether the game changes the match's scene
        bool GodotChangesScene => godotChangesScene ??= GodotNames("ChangeSceneToFile", "ChangeSceneToPacked", "ReloadCurrentScene").Any(at => IsGodotSceneChange(at.Symbol as IMethodSymbol));

        // ...and may have a node that is in no scene then: one kept by the root, or beside the current scene or an owner
        bool GodotKeepsAny => godotKeepsAny ??= GodotChangesScene && (GodotNames("Root").Any(at => at.Symbol is IPropertySymbol { ContainingType: { Name: "SceneTree" } tree } && IsGodot(tree))
            || GodotNames("AddSibling", "CallDeferred").Any(at => at.Symbol is IMethodSymbol method && WithReceiver(at.Name).Parent is InvocationExpressionSyntax call && GodotAddsBy(call, method) == "AddSibling"
                && GodotTreeOf(ReceiverOf(call), ModelOf(call.SyntaxTree), out _) is GodotTree.Scene or GodotTree.Owner));

        IEnumerable<(SimpleNameSyntax Name, ISymbol Symbol)> GodotNames(params string[] names)
        {
            foreach (var tree in GameTrees(names))
                foreach (var name in tree.All<SimpleNameSyntax>())
                    if (names.Contains(name.Identifier.ValueText))
                        yield return (name, ModelOf(tree).GetSymbolInfo(name).Symbol);
        }

        // What a node that is added to one of the tree's nodes goes under or beside ("parent", "sibling"), or the line that puts it there
        // ("goes"). null for the top of the scene and nothing more. A physics body is under nothing in the match, so its owner is only the scene
        GodotMadeWith GodotAboveTree(InvocationExpressionSyntax call, GodotTree tree, ExpressionSyntax of, INamedTypeSymbol made, SyntaxNode at)
        {
            var receiver = ReceiverOf(call);
            string to = receiver.ToString(), node = Uncast(GodotAddedNode(call)) is InvocationExpressionSyntax ? "node" : Short(GodotAddedNode(call));
            bool beside = GodotAddsBy(call, (IMethodSymbol)model.GetSymbolInfo(call).Symbol) == "AddSibling";
            if (beside && tree == GodotTree.Root)
            {
                RefuseAt(call, "PGC0009", $"Nothing can be beside `{to}`. Use `{to}.AddChild({node})`.");
                return null;
            }
            if (tree == GodotTree.Owner)
            {
                bool self = SelfEntity(of, code), body = IsGodotBodyNode(made), keeps = beside && GodotChangesScene;
                if (!self && !IsGodotEntityValue(of))
                    RefuseAt(of, "PGC0009", $"`{of}` isn't a node of the match, so it has no `Owner` here.");
                else if (!body || keeps)
                {
                    if (!body && beside)
                        NoteBeside(made, null);
                    return new GodotMadeWith
                    {
                        At = at, Name = beside ? "sibling" : "parent", Text = GodotHierarchyEntity(call, of, false), Type = () => "Entity", Steady = self || IsGodotSteadyName(of), Does = !self && GodotDoes(of),
                        By = body ? null : beside ? "PutBesideOwner" : "PutOwned", Keeps = keeps, Parts = IsGodotComponent(self ? code.Identity : model.GetTypeInfo(of).Type),
                    };
                }
                return null;
            }
            if (GodotDoes(receiver))
                RefuseAt(receiver, "PGC0009", $"Every node has the same tree. Use this one's: `GetTree().{(tree == GodotTree.Root ? "Root" : "CurrentScene")}`.");
            else if (GodotChangesScene && (tree == GodotTree.Root || beside))
                return new GodotMadeWith { At = at, Name = "goes", Steady = true, As = its => $"Godot.KeepMade({its});" };
            else if (GodotKeepsAny)
            {
                string scenes = ScenesName(call);
                return new GodotMadeWith { At = at, Name = "goes", Steady = true, As = its => $"Godot.Levels.Join({its}, {scenes});" };
            }
            return null;
        }
    }
}
