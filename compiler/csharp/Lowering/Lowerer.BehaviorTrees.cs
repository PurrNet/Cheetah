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
            public bool Used;                       // run somewhere: its Run is written
        }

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
                && IsBehaviorStatus(leaf.ReturnType) && Same(leaf.ContainingType, info.AgentType))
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
            info.Used = true;
            f.Time = true;
            // A call of every leaf, so that Settle() gives f what they need
            foreach (var leaf in info.Leaves)
            {
                Learn(leaf);
                f.Calls.Add(new CallSite { Node = call, Callee = leaf, Receiver = f.Self });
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
            string own = OwnerName(info.AgentType);
            if (method.Name == "Reset")
                return own + "." + info.PlaceField + ".Reset()";
            info.Used = true;
            foreach (var leaf in info.Leaves)
                Reach(leaf);
            var args = new List<string> { own, code.TimeName };
            args.AddRange(LeafUnionArgs(BehaviorTreeUnion(info), call));
            return BehaviorTreeName(info, info.RunName) + "(" + string.Join(", ", args) + ")";
        }

        // What every leaf needs, and the component that keeps the tree's place to change, whatever they need of it
        BehaviorLeafUnion BehaviorTreeUnion(BehaviorTreeInfo info)
        {
            var u = ComputeLeafUnion(info.Leaves);
            u.SelfUse = Access.None; // handed first, as `mut`
            return u;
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

        // What all of a tree's leaves need, or of a machine's states' methods (Lowerer.StateMachines.cs), from each one's
        // settled Facts.
        sealed class BehaviorLeafUnion
        {
            public Access Transform, World, GodotBody3D, GodotBody2D, GodotChar3D, GodotChar2D, GodotLayers, GodotVehicle, ChunksStreaming;
            public Access SelfUse;
            public readonly Dictionary<INamedTypeSymbol, Access> Components = new Dictionary<INamedTypeSymbol, Access>(SymbolEqualityComparer.Default);
            public readonly Dictionary<INamedTypeSymbol, Access> Statics = new Dictionary<INamedTypeSymbol, Access>(SymbolEqualityComparer.Default);
            public readonly List<FoundQuery> Queries = new List<FoundQuery>();
            public bool Entity, ViewTime, Devices, Screen, AboveHanded;
            public Access Physics, Physics2D;
        }

        BehaviorLeafUnion ComputeLeafUnion(IEnumerable<IMethodSymbol> leaves)
        {
            var u = new BehaviorLeafUnion();
            foreach (var leaf in leaves)
            {
                var lf = Known(leaf);
                if (lf == null) continue;
                Raise(ref u.Transform, lf.Transform);
                Raise(ref u.World, lf.World);
                Raise(ref u.GodotBody3D, lf.GodotBody3D);
                Raise(ref u.GodotBody2D, lf.GodotBody2D);
                Raise(ref u.GodotChar3D, lf.GodotChar3D);
                Raise(ref u.GodotChar2D, lf.GodotChar2D);
                Raise(ref u.GodotLayers, lf.GodotLayers);
                Raise(ref u.GodotVehicle, lf.GodotVehicle);
                Raise(ref u.ChunksStreaming, lf.ChunksStreaming);
                Raise(ref u.Physics, lf.Physics);
                Raise(ref u.Physics2D, lf.Physics2D);
                if (lf.Entity) u.Entity = true;
                if (lf.ViewTime && lf.ViewTimeParameter == null) u.ViewTime = true;
                if (lf.Devices && lf.DevicesParameter == null) u.Devices = true;
                if (lf.Screen && lf.InputParameter == null) u.Screen = true;
                if (lf.AboveHanded) u.AboveHanded = true;
                if (lf.Self != null) Raise(ref u.SelfUse, lf.Self.Use);
                if (leaf.IsStatic && leaf.Parameters.Length == 1)
                {
                    var p = leaf.Parameters[0];
                    if (IsReferenceParameter(p))
                        u.Entity = true;
                    else
                    {
                        var use = lf.Aliases.TryGetValue(p, out var pb) ? Max(pb.Use, Access.Read) : Access.Read;
                        Raise(ref u.SelfUse, use);
                        if (pb != null && pb.EntityHanded) u.Entity = true;
                    }
                }
                foreach (var b in lf.Components.Where(c => c.Parameter == null && c.Use != Access.None))
                {
                    u.Components.TryGetValue(b.Type, out var cur);
                    Raise(ref cur, b.Use);
                    u.Components[b.Type] = cur;
                }
                foreach (var kv in lf.Statics)
                {
                    u.Statics.TryGetValue(kv.Key, out var cur);
                    Raise(ref cur, kv.Value);
                    u.Statics[kv.Key] = cur;
                }
                if (!WaitsFirst(leaf))
                {
                    foreach (var q in lf.Queries)
                    {
                        var existing = u.Queries.FirstOrDefault(mine => SameQuery(mine, q));
                        if (existing == null)
                            u.Queries.Add(new FoundQuery { Type = q.Type, Tag = q.Tag, Inactive = q.Inactive, Named = q.Named, Read = q.Read, Changed = q.Changed, Binding = q.Binding });
                        else
                        {
                            existing.Read |= q.Read;
                            existing.Changed |= q.Changed;
                        }
                    }
                }
            }
            return u;
        }

        // What the caller hands a function that runs these leaves, in LeafFrameOf's order
        List<string> LeafUnionArgs(BehaviorLeafUnion u, SyntaxNode call)
        {
            var list = new List<string>();
            if (u.Transform != Access.None) list.Add(code.TransformName);
            if (u.GodotBody3D != Access.None) list.Add("body");
            if (u.GodotBody2D != Access.None) list.Add("body");
            if (u.GodotChar3D != Access.None) list.Add("character");
            if (u.GodotChar2D != Access.None) list.Add("character");
            if (u.GodotVehicle != Access.None) list.Add("vehicle");
            if (u.GodotLayers != Access.None) list.Add("layers");
            if (u.GodotLayers == Access.Write) list.Add("filter");
            if (u.ChunksStreaming != Access.None) list.Add("chunksStreaming");
            if (u.SelfUse != Access.None) list.Add(code.Self?.Name ?? "default");
            foreach (var kv in u.Components.OrderBy(k => Qualified(k.Key), StringComparer.Ordinal))
                list.Add(code.Find(kv.Key)?.Name ?? "default");
            if (u.Physics != Access.None) list.Add(code.PhysicsName);
            if (u.Physics2D != Access.None) list.Add(code.Physics2DName);
            if (u.ViewTime) list.Add(code.ViewTimeName);
            if (u.Devices) list.Add(code.DevicesName);
            if (u.Screen) list.Add(code.ScreenName);
            if (u.World != Access.None) list.Add(code.WorldName);
            if (u.Entity) list.Add(code.Own);
            if (u.AboveHanded) list.Add(PlaceAbove(new Spot(), call));
            foreach (var owner in u.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal))
                list.Add(code.StaticsNames.TryGetValue(owner, out var sn) ? sn : "default");
            foreach (var q in u.Queries)
                list.Add(code.Queries.FirstOrDefault(mine => SameQuery(mine, q))?.Name ?? "default");
            return list;
        }

        void EmitBehaviorTrees()
        {
            foreach (var info in behaviorTrees.Values)
            {
                if (!info.Used) continue;
                Into(SpaceOf(info.Field.ContainingType));
                var frame = LeafFrameOf(BehaviorTreeUnion(info), info.AgentType,
                    new List<string> { "mut " + ComponentName(info.AgentType) + " purrSelf", "Time purrTime" });
                if (output.Length > 0) output.Append('\n');
                From(info.Field.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax());
                Line(0, $"BehaviorTrees.Status {info.RunName}({string.Join(", ", frame.Params)})");
                Line(0, "{");
                Line(1, $"tree (purrSelf.{info.PlaceField}, purrTime.tick)");
                Line(1, "{");
                BehaviorNodeLines(2, info.Root, frame);
                Line(1, "}");
                Line(1, $"return purrSelf.{info.PlaceField}.last;");
                Line(0, "}");
            }
        }

        void BehaviorNodeLines(int depth, BehaviorTreeNode node, LeafFrame frame)
        {
            From(node.At);
            if (node.Leaf != null || node.Head.StartsWith("Wait", StringComparison.Ordinal))
            {
                Line(depth, (node.Leaf != null ? LeafCall(node.Leaf, frame) : node.Head) + ";");
                return;
            }
            Line(depth, node.Head);
            Line(depth, "{");
            foreach (var child in node.Children)
                BehaviorNodeLines(depth + 1, child, frame);
            Line(depth, "}");
        }

        // The parameters of a function that runs leaves (a tree's, a state machine's), and the names each leaf's call
        // is handed: what all the leaves need, after `head`
        sealed class LeafFrame
        {
            public List<string> Params;
            public Dictionary<INamedTypeSymbol, string> CompNames, StatNames;
            public List<(FoundQuery Query, string Name)> QueryNames;
        }

        LeafFrame LeafFrameOf(BehaviorLeafUnion u, INamedTypeSymbol agentType, List<string> head)
        {
            var parms = head;
            {
                if (u.Transform != Access.None) parms.Add((u.Transform == Access.Write ? "mut " : "") + "Transform purrTransform");
                if (u.GodotBody3D != Access.None) parms.Add((u.GodotBody3D == Access.Write ? "mut " : "") + "Box3D.Body purrBody");
                if (u.GodotBody2D != Access.None) parms.Add((u.GodotBody2D == Access.Write ? "mut " : "") + "Box2D.Body purrBody");
                if (u.GodotChar3D != Access.None) parms.Add((u.GodotChar3D == Access.Write ? "mut " : "") + "Godot.Character3D purrChar");
                if (u.GodotChar2D != Access.None) parms.Add((u.GodotChar2D == Access.Write ? "mut " : "") + "Godot.Character2D purrChar");
                if (u.GodotVehicle != Access.None) parms.Add((u.GodotVehicle == Access.Write ? "mut " : "") + "Vehicles.Vehicle purrVehicle");
                if (u.GodotLayers != Access.None) parms.Add((u.GodotLayers == Access.Write ? "mut " : "") + "Godot.Layers purrLayers");
                if (u.GodotLayers == Access.Write) parms.Add("mut " + (IsGodot2DBody(agentType) ? "Box2D" : "Box3D") + ".CollisionFilter purrFilter");
                if (u.ChunksStreaming != Access.None) parms.Add((u.ChunksStreaming == Access.Write ? "mut " : "") + "Chunks.Streaming purrChunks");
                if (u.SelfUse != Access.None) parms.Add((u.SelfUse == Access.Write ? "mut " : "") + ComponentName(agentType) + " purrSelf");
                int compIdx = 0;
                var compNames = new Dictionary<INamedTypeSymbol, string>(SymbolEqualityComparer.Default);
                foreach (var kv in u.Components.OrderBy(k => Qualified(k.Key), StringComparer.Ordinal))
                {
                    string cn = "purrComp" + (++compIdx);
                    compNames[kv.Key] = cn;
                    parms.Add((kv.Value == Access.Write ? "mut " : "") + ComponentName(kv.Key) + " " + cn);
                }
                if (u.Physics != Access.None) parms.Add((u.Physics == Access.Write ? "mut " : "") + "Box3D.Physics purrPhysics");
                if (u.Physics2D != Access.None) parms.Add((u.Physics2D == Access.Write ? "mut " : "") + "Box2D.Physics purrPhysics2D");
                if (u.ViewTime) parms.Add("ViewTime purrViewTime");
                if (u.Devices) parms.Add("Devices purrDevices");
                if (u.Screen) parms.Add(ScreenInputType() + " purrScreen");
                if (u.World != Access.None) parms.Add((u.World == Access.Write ? "mut " : "") + "World purrWorld");
                if (u.Entity) parms.Add("Entity purrEntity");
                if (u.AboveHanded) parms.Add("float4x4 purrAbove");
                int statIdx = 0;
                var statNames = new Dictionary<INamedTypeSymbol, string>(SymbolEqualityComparer.Default);
                foreach (var owner in u.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal))
                {
                    string sn = "purrStat" + (++statIdx);
                    statNames[owner] = sn;
                    parms.Add((u.Statics[owner] == Access.Write ? "mut " : "") + StaticsType(owner) + " " + sn);
                }
                int qIdx = 0;
                var queryNames = new List<(FoundQuery Query, string Name)>();
                foreach (var q in u.Queries)
                {
                    string qn = "purrQuery" + (++qIdx);
                    var dq = new FoundQuery
                    {
                        Type = q.Type, Tag = q.Tag, Inactive = q.Inactive, Named = q.Named, Read = q.Read, Changed = q.Changed,
                        Name = qn, Binding = q.Binding ?? Camel(q.Type?.Name ?? "row"),
                    };
                    queryNames.Add((dq, qn));
                    parms.Add(QueryParameter(dq));
                }
                return new LeafFrame { Params = parms, CompNames = compNames, StatNames = statNames, QueryNames = queryNames };
            }
        }

        // One leaf's call, handed what it needs of the frame
        string LeafCall(IMethodSymbol leaf, LeafFrame frame)
        {
            var compNames = frame.CompNames;
            var statNames = frame.StatNames;
            var queryNames = frame.QueryNames;
            {
                {
                    var lf = Known(leaf);
                    var callArgs = new List<string>();
                    if (lf != null)
                    {
                        if (lf.Transform != Access.None) callArgs.Add("purrTransform");
                        if (lf.GodotBody3D != Access.None) callArgs.Add("purrBody");
                        if (lf.GodotBody2D != Access.None) callArgs.Add("purrBody");
                        if (lf.GodotChar3D != Access.None) callArgs.Add("purrChar");
                        if (lf.GodotChar2D != Access.None) callArgs.Add("purrChar");
                        if (lf.GodotVehicle != Access.None) callArgs.Add("purrVehicle");
                        if (lf.GodotLayers != Access.None) callArgs.Add("purrLayers");
                        if (lf.GodotLayers == Access.Write) callArgs.Add("purrFilter");
                        if (lf.ChunksStreaming != Access.None) callArgs.Add("purrChunks");
                        if (lf.Self != null && lf.Self.Use != Access.None) callArgs.Add("purrSelf");
                        foreach (var c in lf.Components.Where(b => b.Parameter == null && b.Use != Access.None))
                            callArgs.Add(compNames[c.Type]);
                        if (lf.Time && lf.TimeParameter == null) callArgs.Add("purrTime");
                        if (PhysicsHanded(lf)) callArgs.Add("purrPhysics");
                        if (Physics2DHanded(lf)) callArgs.Add("purrPhysics2D");
                        if (lf.ViewTime && lf.ViewTimeParameter == null) callArgs.Add("purrViewTime");
                        if (lf.Devices && lf.DevicesParameter == null) callArgs.Add("purrDevices");
                        if (lf.Screen && lf.InputParameter == null) callArgs.Add("purrScreen");
                        if (lf.World != Access.None && lf.WorldParameter == null) callArgs.Add("purrWorld");
                        if (lf.Entity) callArgs.Add("purrEntity");
                        if (lf.AboveHanded) callArgs.Add("purrAbove");
                        foreach (var s in lf.Statics.Keys.OrderBy(Qualified, StringComparer.Ordinal)) callArgs.Add(statNames[s]);
                        if (!WaitsFirst(leaf))
                        {
                            foreach (var q in lf.Queries)
                            {
                                var foundQ = queryNames.FirstOrDefault(x => SameQuery(x.Query, q));
                                callArgs.Add(foundQ.Name ?? "default");
                            }
                        }
                    }
                    if (leaf.IsStatic && leaf.Parameters.Length == 1)
                    {
                        var p = leaf.Parameters[0];
                        callArgs.Add(IsReferenceParameter(p) ? "purrEntity" : "purrSelf");
                        if (lf != null && lf.Aliases.TryGetValue(p, out var pb) && HandedComponent(lf, pb) && pb.EntityHanded)
                            callArgs.Add("purrEntity");
                    }
                    return $"{Reference(leaf)}({string.Join(", ", callArgs)})";
                }
            }
        }

        // ---- Shared package bindings for Chunks ----

        void PackageAddBindings(Facts f, List<string> list, bool entry)
        {
            if (f == null) return;
            if (f.ChunksStreaming != Access.None)
                list.Add((f.ChunksStreaming == Access.Write ? "mut " : "") + "Chunks.Streaming chunksStreaming");
        }

        void PackagePassHiddenArgs(Facts callee, List<string> list)
        {
            if (callee == null) return;
            if (callee.ChunksStreaming != Access.None) list.Add("chunksStreaming");
        }

        void PackageAddHeardShared(Facts f, List<string> shared, List<string> taken, List<string> passed)
        {
            if (f == null) return;
            if (f.ChunksStreaming != Access.None)
            {
                string binding = (f.ChunksStreaming == Access.Write ? "mut " : "") + "Chunks.Streaming chunksStreaming";
                shared.Add(binding);
                taken.Add(binding);
                passed.Add("chunksStreaming");
            }
        }
    }
}
