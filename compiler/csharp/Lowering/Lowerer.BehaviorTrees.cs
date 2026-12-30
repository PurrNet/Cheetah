// Deterministic behavior trees (`BehaviorTree<T>`, `BehaviorNode<T>`, `BehaviorStatus`):
// lowers to a `tree` statement over packages/behaviortrees (`BehaviorTrees.Mind`, `BehaviorTrees.Status`). Where an
// object is in each tree is a hidden field of its class's component, one a tree. What is wrong with a tree's shape is
// purrc's to say (compiler/src/state_forms.inc).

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
        sealed class BehaviorTreeInfo
        {
            public IFieldSymbol Field;
            public INamedTypeSymbol AgentType;
            public string PlaceField;               // the hidden field in AgentType's component
            public string RunName;
            public BehaviorTreeNode Root;
            public readonly List<IMethodSymbol> Leaves = new List<IMethodSymbol>();
        }

        // A tree's function as it runs for a class: one for every class whose steps are the same bodies.
        sealed class BehaviorTreeRun
        {
            public BehaviorTreeInfo Tree;
            public INamedTypeSymbol For;            // the class, for what each step resolves to
            public string Name;
        }

        readonly List<BehaviorTreeRun> behaviorTreeRuns = new List<BehaviorTreeRun>();

        sealed class BehaviorTreeNode
        {
            public string Head;                     // `Selector`, `Repeat (3)`; null for a leaf
            public IMethodSymbol Leaf;
            public readonly List<BehaviorTreeNode> Children = new List<BehaviorTreeNode>();
            public SyntaxNode At;
        }

        bool behaviorTreesDiscovered;
        readonly Dictionary<IFieldSymbol, BehaviorTreeInfo> behaviorTrees = new Dictionary<IFieldSymbol, BehaviorTreeInfo>(SymbolEqualityComparer.Default);

        static bool IsBehaviorTreeType(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "BehaviorTree" && n.TypeArguments.Length == 1 && IsPurrApi(n);

        static bool IsBehaviorNodeType(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "BehaviorNode" && n.TypeArguments.Length == 1 && IsPurrApi(n);

        static bool IsBehaviorStatus(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "BehaviorStatus" && IsPurrApi(n);

        void DiscoverBehaviorTrees()
        {
            // Reached needs the leaves before classifying sends. A generator-only study can skip Reached.
            if (behaviorTreesDiscovered) return;
            behaviorTreesDiscovered = true;
            foreach (var tree in GameTreesOf("BehaviorTree"))
            {
                var m = ModelOf(tree);
                foreach (var fieldDecl in tree.Declared<FieldDeclarationSyntax>())
                {
                    foreach (var variable in fieldDecl.Declaration.Variables)
                    {
                        if (!(m.GetDeclaredSymbol(variable) is IFieldSymbol field)) continue;
                        if (!IsBehaviorTreeType(field.Type)) continue;
                        if (!field.IsStatic || !field.IsReadOnly)
                        {
                            Report(variable.Identifier, "PCS0595", $"`{field.Name}` must be `static readonly` because it's a `BehaviorTree<T>`.");
                            continue;
                        }
                        if (variable.Initializer?.Value == null)
                        {
                            Report(variable.Identifier, "PCS0595", $"Initialize `{field.Name}` with a tree, like `BehaviorTree<Guard>.Selector(...)`.");
                            continue;
                        }
                        var agentType = ((INamedTypeSymbol)field.Type).TypeArguments[0] as INamedTypeSymbol;
                        if (agentType == null || !IsIdentity(agentType))
                        {
                            Report(variable.Identifier, "PCS0595", $"`BehaviorTree<{((INamedTypeSymbol)field.Type).TypeArguments[0].Name}>` needs a simulated identity class as its type argument.");
                            continue;
                        }
                        string prefix = field.ContainingType.Name + "_" + field.Name;
                        var info = new BehaviorTreeInfo
                        {
                            Field = field,
                            AgentType = agentType,
                            // A tree may be declared in another class than the one it runs: two of one name stay two
                            PlaceField = "purrTree_" + (Same(field.ContainingType, agentType) ? "" : field.ContainingType.Name + "_") + field.Name,
                            RunName = prefix + "_Run",
                        };
                        info.Root = ParseBehaviorNode(m, variable.Initializer.Value, info);
                        if (info.Root != null)
                        {
                            behaviorTrees[field] = info;
                        }
                    }
                }
            }
        }

        // Null once what is wrong was said
        BehaviorTreeNode ParseBehaviorNode(CachedModel m, ExpressionSyntax expr, BehaviorTreeInfo info)
        {
            expr = Strip(expr);
            // Leaf lambda: `g => g.See()`
            if (expr is SimpleLambdaExpressionSyntax simple)
                return ParseBehaviorLeafLambda(m, simple.Body, info);
            if (expr is ParenthesizedLambdaExpressionSyntax paren && paren.ParameterList.Parameters.Count == 1)
                return ParseBehaviorLeafLambda(m, paren.Body, info);
            // Leaf method group: `BehaviorTree<Guard>.Leaf(See)` where `static BehaviorStatus See(Guard g)`
            if (expr is IdentifierNameSyntax || expr is MemberAccessExpressionSyntax)
            {
                var si = m.GetSymbolInfo(expr);
                var leaf = si.Symbol as IMethodSymbol ?? si.CandidateSymbols.OfType<IMethodSymbol>().FirstOrDefault(cm =>
                    cm.IsStatic && cm.Parameters.Length == 1 && Same(cm.Parameters[0].Type, info.AgentType) && IsBehaviorStatus(cm.ReturnType));
                if (leaf != null && leaf.IsStatic && leaf.Parameters.Length == 1
                    && Same(leaf.Parameters[0].Type, info.AgentType) && IsBehaviorStatus(leaf.ReturnType))
                {
                    return BehaviorLeaf(leaf, expr, info);
                }
            }

            if (expr is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol method && IsBehaviorTreeType(method.ContainingType))
            {
                var args = call.ArgumentList.Arguments;
                if (method.Name == "Leaf" && args.Count == 1)
                    return ParseBehaviorNode(m, args[0].Expression, info);
                bool number = method.Name is "Repeat" or "Cooldown" or "Wait";
                if (number || method.Name is "Sequence" or "Selector" or "Inverter" or "Succeeder")
                {
                    object count = number && args.Count > 0 ? m.GetConstantValue(args[0].Expression).Value : null;
                    if (number && !(count is int))
                    {
                        Report(call, "PCS0595", $"`BehaviorTree.{method.Name}` takes a constant number of {(method.Name == "Repeat" ? "times" : "ticks")}: a literal or a `const int`.");
                        return null;
                    }
                    var node = new BehaviorTreeNode { Head = number ? $"{method.Name} ({count})" : method.Name, At = call };
                    foreach (var arg in args.Skip(number ? 1 : 0))
                    {
                        var child = ParseBehaviorNode(m, arg.Expression, info);
                        if (child == null) return null;
                        node.Children.Add(child);
                    }
                    return node;
                }
            }
            Report(expr, "PCS0595", $"`{expr}` isn't a `BehaviorTree` node. Use `Selector`, `Sequence`, `Inverter`, `Succeeder`, `Repeat`, `Cooldown`, `Wait` or a leaf like `g => g.Method()`.");
            return null;
        }

        BehaviorTreeNode ParseBehaviorLeafLambda(CachedModel m, CSharpSyntaxNode body, BehaviorTreeInfo info)
        {
            if (body is InvocationExpressionSyntax call && call.ArgumentList.Arguments.Count == 0
                && m.GetSymbolInfo(call).Symbol is IMethodSymbol leaf && !leaf.IsStatic
                && IsBehaviorStatus(leaf.ReturnType) && IsUnder(info.AgentType, leaf.ContainingType))
            {
                return BehaviorLeaf(leaf, body, info);
            }
            Report(body, "PCS0595", $"A leaf must call a method of `{info.AgentType.Name}` that takes no parameters and returns `BehaviorStatus`, like `g => g.Attack()`.");
            return null;
        }

        static BehaviorTreeNode BehaviorLeaf(IMethodSymbol leaf, SyntaxNode at, BehaviorTreeInfo info)
        {
            if (!info.Leaves.Any(x => Same(x, leaf)))
                info.Leaves.Add(leaf);
            return new BehaviorTreeNode { Leaf = leaf, At = at };
        }

        BehaviorTreeInfo BehaviorTreeOf(ExpressionSyntax receiver, CachedModel m)
        {
            if (receiver == null) return null;
            if (m.GetSymbolInfo(Strip(receiver)).Symbol is IFieldSymbol field && behaviorTrees.TryGetValue(field, out var info))
                return info;
            return null;
        }

        // The hidden fields of a class's component (Identity.cs, the component's fields): where the object is in each of
        // its trees
        List<(string Text, SyntaxNode At)> BehaviorTreeFields(INamedTypeSymbol type)
        {
            DiscoverBehaviorTrees();
            var lines = new List<(string, SyntaxNode)>();
            foreach (var info in behaviorTrees.Values.Where(i => Same(i.AgentType, type)).OrderBy(i => i.PlaceField, StringComparer.Ordinal))
            {
                lines.Add(("BehaviorTrees.Mind " + info.PlaceField + ";", info.Field.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax()));
            }
            return lines;
        }

        // The component of the code's own object that keeps the tree's place: its class's, or that of the class above it
        // the tree is of. Null where the code runs for no such object.
        Bound BehaviorTreePlace(Facts f, BehaviorTreeInfo info, SyntaxNode at) =>
            f?.Self == null ? null : Same(f.Self.Type, info.AgentType) ? f.Self
            : f.Self.Type is INamedTypeSymbol under && IsAbove(info.AgentType, under) ? f.Bind(info.AgentType, true, at, f.Method) : null;

        void BehaviorTreeNoteCall(Facts f, InvocationExpressionSyntax call, IMethodSymbol method, CachedModel m)
        {
            if (f == null || !IsBehaviorTreeType(method.ContainingType)) return;
            if (!(call.Expression is MemberAccessExpressionSyntax on)) return;
            var info = BehaviorTreeOf(on.Expression, m);
            if (info == null || call.ArgumentList.Arguments.Count != 1) return;
            var of = call.ArgumentList.Arguments[0].Expression;
            if (!SelfEntity(of, f))
            {
                if (method.Name == "Reset" && HeldOf(of, f) is Held held)
                    Reached(f, held, Access.Write);
                return;
            }
            var place = BehaviorTreePlace(f, info, call);
            if (place == null) return;
            Raise(ref place.Use, Access.Write);
            if (method.Name != "Run") return;
            f.Time = true;
            // A call of every leaf, so that Settle() gives f what they need, each to the body the object's class runs
            foreach (var leaf in info.Leaves)
            {
                var site = new CallSite { Node = call, Callee = leaf, Receiver = f.Self };
                InheritedSite(f, site, null);
                Learn(site.Callee);
                f.Calls.Add(site);
            }
        }

        string BehaviorTreeTypeName(INamedTypeSymbol named)
        {
            if (IsBehaviorStatus(named))
            {
                return "BehaviorTrees.Status";
            }
            return null;
        }

        string BehaviorTreeMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (IsBehaviorStatus(symbol.ContainingType))
            {
                return "BehaviorTrees.Status." + symbol.Name;
            }
            return null;
        }

        string BehaviorTreeCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsBehaviorTreeType(method.ContainingType)) return null;
            if (!(call.Expression is MemberAccessExpressionSyntax on)) return null;
            var info = BehaviorTreeOf(on.Expression, model);
            if (info == null)
            {
                Report(call, "PCS0595", "Call `BehaviorTree.Run` and `Reset` on a `static readonly BehaviorTree<T>` field.");
                return "default";
            }
            var place = call.ArgumentList.Arguments.Count == 1 && SelfEntity(call.ArgumentList.Arguments[0].Expression, code)
                ? BehaviorTreePlace(code, info, call) : null;
            if (place == null)
            {
                Report(call, "PCS0595", method.Name == "Run"
                    ? $"`{info.Field.Name}.Run` runs for the object whose code calls it: pass `this`, from a method of `{info.AgentType.Name}`."
                    : $"Reset `{info.Field.Name}` of `this` in a method of `{info.AgentType.Name}`, or of another object as a statement of its own: `{info.Field.Name}.Reset(other);`.");
                return "default";
            }
            if (method.Name == "Reset")
                return OwnerName(info.AgentType) + "." + info.PlaceField + ".Reset()";
            var at = view ?? code.Identity;
            if (PicksItsOwn && info.Leaves.Any(leaf => !leaf.IsStatic && Dispatches(leaf, at)))
            {
                Report(call, "PCS0595", $"A class under `{at.Name}` overrides a step of `{info.Field.Name}`, which a [Command] can't run directly. Move `{call}` into a method and call that here.");
                return "default";
            }
            foreach (var leaf in info.Leaves)
            {
                var body = LeafBody(leaf, at);
                if (body.Method.IsAbstract)
                {
                    Report(call, "PCS0501", $"`{leaf.Name}` is abstract, and no class this runs for overrides it. Override it in a class that derives from `{leaf.ContainingType.Name}` (`{OverrideOf(leaf)} {{ ... }}`), or give it a body and make it `virtual`.");
                    return "default";
                }
                if (Same(body.View, body.Method.ContainingType))
                    Reach(body.Method);
                else
                    Want(body.Method, body.View, false);
            }
            return BehaviorTreeName(info, RunFor(info, at).Name) + "()";
        }

        // What a step runs for an object of `at`, and the class it's compiled for (Identity.Inherit, ViewOf)
        (IMethodSymbol Method, INamedTypeSymbol View) LeafBody(IMethodSymbol leaf, INamedTypeSymbol at)
        {
            if (leaf.IsStatic || !Inherits)
                return (leaf, leaf.ContainingType);
            var method = Resolve(at, leaf);
            return (method, ViewOf(method, at));
        }

        // The tree's function for objects of `at`: that of the highest class whose steps are all the same bodies.
        BehaviorTreeRun RunFor(BehaviorTreeInfo info, INamedTypeSymbol at)
        {
            bool Alike(INamedTypeSymbol above) => info.Leaves.All(leaf =>
            {
                var (own, theirs) = (LeafBody(leaf, at), LeafBody(leaf, above));
                return Same(own.Method, theirs.Method) && Same(own.View, theirs.View);
            });
            at = Lineage(at).TakeWhile(c => IsUnder(c, info.AgentType)).Last(Alike);
            var run = behaviorTreeRuns.FirstOrDefault(r => r.Tree == info && Same(r.For, at));
            if (run == null)
                behaviorTreeRuns.Add(run = new BehaviorTreeRun { Tree = info, For = at, Name = Same(at, info.AgentType) ? info.RunName : info.RunName + "_" + at.Name });
            return run;
        }

        // Another object's, `Sentinel.Brain.Reset(otherSentinel)`, a statement or a method's `=>`:
        // `world.Edit<Sentinel>(other, s) { s.purrTree_Brain.Reset(); }`.
        bool BehaviorTreeResetStatement(ExpressionSyntax e, int depth)
        {
            if (code == null || !(e is InvocationExpressionSyntax call)
                || !(call.Expression is MemberAccessExpressionSyntax on)
                || !(model.GetSymbolInfo(call).Symbol is IMethodSymbol method)
                || !IsBehaviorTreeType(method.ContainingType) || method.Name != "Reset")
                return false;
            var info = BehaviorTreeOf(on.Expression, model);
            if (info == null || call.ArgumentList.Arguments.Count != 1)
                return false;
            var arg = Strip(call.ArgumentList.Arguments[0].Expression);
            if (SelfEntity(arg, code))
                return false;
            string ent = HeldOf(arg, code) is Held held ? EntityOf(held, call) : Expression(arg);
            string editVar = Fresh("purrOther");
            From(e);
            Line(depth, $"{TheWorld(call)}.Edit<{ComponentName(info.AgentType)}>({ent}, {editVar}) {{ {editVar}.{info.PlaceField}.Reset(); }}");
            return true;
        }

        string BehaviorTreeName(BehaviorTreeInfo info, string name)
        {
            var of = SpaceOf(info.Field.ContainingType);
            return string.IsNullOrEmpty(of) || of == space ? name : of + "." + name;
        }

        void EmitBehaviorTrees()
        {
            foreach (var run in behaviorTrees.Values.SelectMany(tree => behaviorTreeRuns.Where(r => r.Tree == tree)))
            {
                var info = run.Tree;
                Into(SpaceOf(info.Field.ContainingType));
                if (output.Length > 0) output.Append('\n');
                From(info.Field.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax());
                Line(0, $"BehaviorTrees.Status {run.Name}()" + RunnerGiven(info.AgentType, info.Leaves));
                Line(0, "{");
                Line(1, $"tree (purrSelf.{info.PlaceField}, purrTime.tick)");
                Line(1, "{");
                BehaviorNodeLines(2, info.Root, run.For);
                Line(1, "}");
                Line(1, $"return purrSelf.{info.PlaceField}.last;");
                Line(0, "}");
            }
        }

        void BehaviorNodeLines(int depth, BehaviorTreeNode node, INamedTypeSymbol at)
        {
            From(node.At);
            if (node.Leaf != null || node.Head.StartsWith("Wait", StringComparison.Ordinal))
            {
                Line(depth, (node.Leaf != null ? LeafCall(node.Leaf, at) : node.Head) + ";");
                return;
            }
            Line(depth, node.Head);
            Line(depth, "{");
            foreach (var child in node.Children)
                BehaviorNodeLines(depth + 1, child, at);
            Line(depth, "}");
        }

        // What a function that runs a tree's leaves is given: the component
        // that keeps its place, to change, and the clock. What the leaves need purrc adds. A static leaf that takes the
        // agent as a parameter is passed it, and its entity where it needs that.
        string RunnerGiven(INamedTypeSymbol agent, IEnumerable<IMethodSymbol> leaves)
        {
            var needs = new List<string> { "mut " + ComponentName(agent) + " purrSelf", "Time purrTime" };
            if (leaves.Any(leaf => LeafArguments(leaf).Contains("purrEntity")))
                needs.Add("Entity purrEntity");
            return Given(needs);
        }

        // One leaf's call, for an object of `at`
        string LeafCall(IMethodSymbol leaf, INamedTypeSymbol at)
        {
            var (method, compiled) = LeafBody(leaf, at);
            var of = SpaceOf(method);
            string name = Same(compiled, method.ContainingType) ? Reference(method)
                : (string.IsNullOrEmpty(of) || of == space ? "" : of + ".") + ViewNameFor(method, compiled);
            return name + "(" + string.Join(", ", LeafArguments(leaf)) + ")";
        }

        List<string> LeafArguments(IMethodSymbol leaf)
        {
            var list = new List<string>();
            if (!leaf.IsStatic || leaf.Parameters.Length != 1)
                return list;
            var p = leaf.Parameters[0];
            list.Add(IsReferenceParameter(p) ? "purrEntity" : "purrSelf");
            if (Known(leaf) is Facts callee && callee.Aliases.TryGetValue(p, out var handed) && HandedComponent(callee, handed) && handed.EntityHanded)
                list.Add("purrEntity");
            return list;
        }

        // ---- Shared package bindings for Chunks ----

        void PackageAddBindings(Facts f, List<string> list, bool entry)
        {
            if (f == null) return;
            if (f.ChunksStreaming != Access.None)
                list.Add((f.ChunksStreaming == Access.Write ? "mut " : "") + "Chunks.Streaming chunksStreaming");
        }
    }
}
