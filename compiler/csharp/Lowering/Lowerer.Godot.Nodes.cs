// Godot 4 .NET node properties, physics bodies (Box3D & Box2D), CharacterBody2D, queries,
// Godot.Input, PackedScene instantiation, QueueFree, ToSignal waits, and ownership in simulated C#.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // ---- Facts learned for Godot node members & calls ----

        static bool IsGodotInstantiateDecl(LocalDeclarationStatementSyntax decl, CachedModel m)
        {
            foreach (var v in decl.Declaration.Variables)
            {
                if (v.Initializer == null) continue;
                var init = Strip(v.Initializer.Value);
                if (init is InvocationExpressionSyntax ic && m.GetSymbolInfo(ic).Symbol is IMethodSymbol im
                    && IsGodotPackedScene(im.ContainingType) && im.Name == "Instantiate")
                    return true;
                if (init is BinaryExpressionSyntax ae && ae.IsKind(SyntaxKind.AsExpression)
                    && Strip(ae.Left) is InvocationExpressionSyntax aic && m.GetSymbolInfo(aic).Symbol is IMethodSymbol aim
                    && IsGodotPackedScene(aim.ContainingType) && aim.Name == "Instantiate")
                    return true;
            }
            return false;
        }

        static bool ReferencesLocal(SyntaxNode node, ILocalSymbol local, CachedModel m)
        {
            foreach (var id in node.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>())
            {
                if (id.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(id).Symbol, local))
                    return true;
            }
            return false;
        }

        // What a line after `var node = Scene.Instantiate<T>();` says the node is made with: the member it sets, or the call that
        // gives it an owner or a chunk, or adds it (`attaches`). null for a line that is none of these, and for one whose value
        // asks something of the node itself, which the Spawn's own line can't.
        static ExpressionSyntax GodotSpawnPart(StatementSyntax line, ILocalSymbol local, CachedModel m, out bool attaches)
        {
            attaches = false;
            bool names(ExpressionSyntax e) => e != null && Same(m.GetSymbolInfo(Strip(e)).Symbol, local);
            var said = (line as ExpressionStatementSyntax)?.Expression;
            if (said is AssignmentExpressionSyntax assign && assign.IsKind(SyntaxKind.SimpleAssignmentExpression)
                && Strip(assign.Left) is MemberAccessExpressionSyntax set && names(set.Expression))
                return IsGodotChanged(m.GetSymbolInfo(set).Symbol) || ReferencesLocal(assign.Right, local, m) ? null : assign.Left;
            if (!(said is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            var arguments = call.ArgumentList.Arguments;
            if (method.Name == "GiveOwnership" && arguments.Count == 1 && names(ReceiverOf(call)) && !ReferencesLocal(arguments[0], local, m)
                || method.Name == "Attach" && IsChunksType(method.ContainingType) && arguments.Count == 2 && names(arguments[0].Expression) && !ReferencesLocal(arguments[1], local, m))
                return call;
            attaches = method.Name is "AddSibling" or "AddChild" && IsGodot(method.ContainingType) && arguments.Count >= 1 && names(arguments[0].Expression);
            return attaches ? call : null;
        }

        // A member of a node that is changed in a line of its own, whoever's node it is, and isn't among what one is made with
        static bool IsGodotChanged(ISymbol member) =>
            member is IFieldSymbol { Name: "Rewind" } && IsGodotNodeBase(member.ContainingType)
            || member is IPropertySymbol { Name: "CollisionLayer" or "CollisionMask" } && IsGodot(member.ContainingType);

        // Where a scene code instantiates comes into the match, and what it's made with.
        //
        // `var node = Scene.Instantiate<T>();` starts with the values the scene has. The lines up to the one that adds it, and those
        // right after that one (`AddChild(node); node.GlobalPosition = at;`), that only say what it's made with go into its Spawn,
        // written where the last of them is. Every other line is written as it is, where it is: one that needs the node before it's
        // added (`node.ApplyCentralImpulse(push);`, `Target = node;`) has the Spawn right before it, and the node is as any other from
        // there on. As GDScript's (godot/addons/purr/build/purr_lower_made.gd).
        sealed class GodotSpawn
        {
            public readonly HashSet<StatementSyntax> With = new HashSet<StatementSyntax>();     // The lines before it's added that say what it's made with
            public readonly HashSet<StatementSyntax> Before = new HashSet<StatementSyntax>();   // Those that need it before it's added
            public readonly HashSet<StatementSyntax> Freed = new HashSet<StatementSyntax>();    // Those that free it instead of adding it
            // Those that add it, and after each the lines that say what it's made with
            public readonly Dictionary<StatementSyntax, List<StatementSyntax>> Adds = new Dictionary<StatementSyntax, List<StatementSyntax>>();
            public readonly HashSet<StatementSyntax> Kept = new HashSet<StatementSyntax>();     // ...of which these have it used later
            public readonly List<ExpressionSyntax> Parts = new List<ExpressionSyntax>();        // The part of each line it's made with (GodotSpawnPart)
            public readonly List<ExpressionSyntax> Under = new List<ExpressionSyntax>();        // ...of which these are said once it's added
            public StatementSyntax Left;                                                        // The first of Before that a way on from leaves it out
        }

        // The lines of a block, of a `case`, or of a branch that is one line
        static IReadOnlyList<StatementSyntax> StatementsOf(StatementSyntax body) => body is BlockSyntax block ? (IReadOnlyList<StatementSyntax>)block.Statements : new[] { body };

        // The lists of lines right in one that branches, one of which runs. null for any other
        static List<IReadOnlyList<StatementSyntax>> BranchesOf(StatementSyntax line)
        {
            switch (line)
            {
                case BlockSyntax block:
                    return new List<IReadOnlyList<StatementSyntax>> { block.Statements };
                case IfStatementSyntax test:
                    var lists = new List<IReadOnlyList<StatementSyntax>> { StatementsOf(test.Statement) };
                    if (test.Else != null) lists.Add(StatementsOf(test.Else.Statement));
                    return lists;
                case SwitchStatementSyntax by:
                    return by.Sections.Select(section => (IReadOnlyList<StatementSyntax>)section.Statements).ToList();
            }
            return null;
        }

        static bool GodotAdds(StatementSyntax line, ILocalSymbol local, CachedModel m) => GodotSpawnPart(line, local, m, out bool attaches) != null && attaches;

        static bool GodotAddsIn(SyntaxNode node, ILocalSymbol local, CachedModel m) => node.DescendantNodesAndSelf().OfType<ExpressionStatementSyntax>().Any(line => GodotAdds(line, local, m));

        // `node.QueueFree();` of one that isn't added
        static bool GodotFrees(StatementSyntax line, ILocalSymbol local, CachedModel m) =>
            line is ExpressionStatementSyntax { Expression: InvocationExpressionSyntax call } && m.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "QueueFree" or "Free" } method
            && IsGodot(method.ContainingType) && ReceiverOf(call) is ExpressionSyntax of && Same(m.GetSymbolInfo(Strip(of)).Symbol, local);

        static GodotSpawn GodotSpawnLines(IReadOnlyList<StatementSyntax> lines, int index, ILocalSymbol local, CachedModel m)
        {
            var spawn = new GodotSpawn();
            GodotPlan(spawn, lines, index + 1, local, m);
            return spawn;
        }

        static void GodotPlan(GodotSpawn spawn, IReadOnlyList<StatementSyntax> lines, int from, ILocalSymbol local, CachedModel m)
        {
            bool used(StatementSyntax line) => ReferencesLocal(line, local, m);
            for (int j = from; j < lines.Count; j++)
            {
                var part = GodotSpawnPart(lines[j], local, m, out bool attaches);
                if (part != null)
                {
                    spawn.Parts.Add(part);
                    if (!attaches)
                    {
                        spawn.With.Add(lines[j]);
                        continue;
                    }
                    var with = new List<StatementSyntax>();
                    var between = new List<StatementSyntax>();   // Plain locals (`float angle = ...;`), which are its own only where a line of it follows
                    int k = j + 1;
                    for (; k < lines.Count; k++)
                    {
                        if (lines[k] is LocalDeclarationStatementSyntax plain && !IsGodotInstantiateDecl(plain, m) && !used(plain))
                        {
                            between.Add(plain);
                            continue;
                        }
                        if (!(GodotSpawnPart(lines[k], local, m, out bool again) is ExpressionSyntax said) || again)
                            break;
                        with.AddRange(between);
                        between.Clear();
                        with.Add(lines[k]);
                        spawn.Parts.Add(said);
                        spawn.Under.Add(said);
                    }
                    spawn.Adds[lines[j]] = with;
                    if (lines.Skip(j + 1).Any(line => !with.Contains(line) && used(line)))
                        spawn.Kept.Add(lines[j]);
                    return;
                }
                if (!used(lines[j]))
                    continue;
                if (GodotFrees(lines[j], local, m))
                {
                    spawn.Freed.Add(lines[j]);
                    return;
                }
                // Branches that add it, with nothing that uses it past them: each has a Spawn of its own
                if (BranchesOf(lines[j]) is List<IReadOnlyList<StatementSyntax>> branches && GodotAddsIn(lines[j], local, m) && !lines.Skip(j + 1).Any(used)
                    && !lines[j].DescendantNodes().OfType<IdentifierNameSyntax>().Any(id => id.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(id).Symbol, local)
                        && !branches.Any(branch => branch.Any(line => line.Span.Contains(id.Span)))))
                {
                    foreach (var branch in branches)
                        GodotPlan(spawn, branch, 0, local, m);
                    return;
                }
                spawn.Before.Add(lines[j]);
                var rest = lines.Skip(j).ToList();
                foreach (var add in rest.SelectMany(line => line.DescendantNodesAndSelf()).OfType<ExpressionStatementSyntax>().Where(line => GodotAdds(line, local, m)))
                {
                    spawn.Adds[add] = new List<StatementSyntax>();
                    spawn.Parts.Add(add.Expression);
                    if (GodotLeftOut(rest, local, m))
                        spawn.Left ??= lines[j];
                }
                return;
            }
        }

        // Whether a way through these lines leaves a node that is in the match out of the scene: it's neither added nor freed there,
        // or only once the code has waited
        static bool GodotLeftOut(IReadOnlyList<StatementSyntax> lines, ILocalSymbol local, CachedModel m)
        {
            bool left = false;
            // Whether a way through goes on past the lines without it (`open`)
            bool walk(IReadOnlyList<StatementSyntax> of, bool open, List<bool> broken)
            {
                foreach (var line in of)
                {
                    if (!open) return false;
                    if (GodotAdds(line, local, m) || GodotFrees(line, local, m)) return false;
                    switch (line)
                    {
                        case BlockSyntax block:
                            open = walk(block.Statements, true, broken);
                            continue;
                        case IfStatementSyntax test:
                            left |= GodotWaits(test.Condition);
                            bool then = walk(StatementsOf(test.Statement), true, broken), otherwise = test.Else == null || walk(StatementsOf(test.Else.Statement), true, broken);
                            open = then || otherwise;
                            continue;
                        case SwitchStatementSyntax by:
                            var broke = new List<bool>();
                            bool past = !by.Sections.Any(section => section.Labels.Any(label => label is DefaultSwitchLabelSyntax));
                            foreach (var section in by.Sections)
                                past |= walk(section.Statements, true, broke);
                            open = past || broke.Count > 0;
                            continue;
                        case BreakStatementSyntax when broken != null:
                            broken.Add(true);
                            return false;
                    }
                    left |= GodotWaits(line) || line is ReturnStatementSyntax or BreakStatementSyntax or ContinueStatementSyntax or GotoStatementSyntax or ThrowStatementSyntax
                        || line.DescendantNodes(at => !(at is AnonymousFunctionExpressionSyntax || at is LocalFunctionStatementSyntax)).Any(at => at is ReturnStatementSyntax or GotoStatementSyntax)
                        || GodotAddsIn(line, local, m);   // (a loop may add it more than once, or not at all)
                }
                return open;
            }
            return walk(lines, true, null) || left;
        }

        static bool GodotWaits(SyntaxNode node) =>
            node.DescendantNodesAndSelf(at => !(at is AnonymousFunctionExpressionSyntax || at is LocalFunctionStatementSyntax)).Any(at => at is AwaitExpressionSyntax or YieldStatementSyntax);

        // Says what a method asks of a node it added in this tick that isn't there yet: what is under it comes with it, at the
        // end of the tick
        void GodotMadeUses(IEnumerable<StatementSyntax> lines, ILocalSymbol local)
        {
            foreach (var id in lines.SelectMany(s => s.DescendantNodesAndSelf()).OfType<IdentifierNameSyntax>())
                if (id.Identifier.ValueText == local.Name && Same(model.GetSymbolInfo(id).Symbol, local) && !WaitedSince(local, id)
                    && id.Parent is MemberAccessExpressionSyntax asked && asked.Expression == id
                    && (model.GetSymbolInfo(asked).Symbol is IMethodSymbol { Name: "GetChild" or "GetChildCount" } under && IsGodot(under.ContainingType)
                        || IsGodotNodeUnder(asked) && !lines.TakeWhile(s => s.SpanStart < id.SpanStart).Any(s => SetsMember(s, asked))))
                    RefuseAt(asked, "PCS0524", GodotUnderMade(local, asked));
        }

        string GodotUnderMade(ILocalSymbol local, ExpressionSyntax asked) =>
            $"The nodes under `{local.Name}` spawn with it at the end of the tick, so `{Short(asked)}` can't be used here yet. Set a field of `{local.Name}`'s own here (`{local.Name}.Goal = ...;`), and use it in its own `[On<Events.EarlySpawned>] void OnEarlySpawned()`.";

        // `node.GetNode<T>("Path")` of a node this code has just made. null for any other
        ILocalSymbol GodotMadeChild(InvocationExpressionSyntax call) =>
            model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "GetNode" or "GetNodeOrNull" } method && IsGodot(method.ContainingType)
            && ReceiverOf(call) is ExpressionSyntax receiver && model.GetSymbolInfo(Strip(receiver)).Symbol is ILocalSymbol local && !WaitedSince(local, call)
            && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Parent.Parent: LocalDeclarationStatementSyntax decl } && IsGodotInstantiateDecl(decl, model)
                ? local : null;

        readonly HashSet<SyntaxNode> godotChildrenTold = new HashSet<SyntaxNode>(); // (each said once, however often its line is read)

        // `node.Muzzle`: a field the Inspector set to a node under it
        bool IsGodotNodeUnder(MemberAccessExpressionSyntax asked) =>
            !IsWritten(asked) && model.GetSymbolInfo(asked).Symbol is ISymbol field && (field is IFieldSymbol || field is IPropertySymbol)
            && IsIdentity(field.ContainingType) && field.GetAttributes().Any(a => a.AttributeClass?.Name == "ExportAttribute")
            && FieldKind(field) == "state" && (field is IFieldSymbol f ? f.Type : ((IPropertySymbol)field).Type) is ITypeSymbol type
            && (IsIdentity(type) || IsGodotEntityNode(type) || type is IArrayTypeSymbol many && (IsIdentity(many.ElementType) || IsGodotEntityNode(many.ElementType)));

        bool SetsMember(StatementSyntax line, MemberAccessExpressionSyntax asked) =>
            line.DescendantNodesAndSelf().OfType<AssignmentExpressionSyntax>().Any(set => Strip(set.Left) is MemberAccessExpressionSyntax left
                && Same(model.GetSymbolInfo(left).Symbol, model.GetSymbolInfo(asked).Symbol) && Strip(left.Expression).ToString() == Strip(asked.Expression).ToString());

        void GodotLearnSpawns(Facts f)
        {
            if (!IsGodotHost || f?.Code == null) return;
            var m = f.Model;
            var saved = model;
            model = m;
            foreach (var block in f.Code.DescendantNodesAndSelf().Where(at => at is BlockSyntax or SwitchSectionSyntax))
            {
                if (InShown(f, block)) continue;   // (a scene made there is drawn, not the match's)
                var stmts = StatementsIn(block);
                for (int i = 0; i < stmts.Count; i++)
                {
                    if (!(stmts[i] is LocalDeclarationStatementSyntax decl) || decl.Declaration.Variables.Count != 1)
                        continue;
                    var v = decl.Declaration.Variables[0];
                    if (v.Initializer == null) continue;
                    var init = Strip(v.Initializer.Value);
                    bool isInst = init is InvocationExpressionSyntax ic && m.GetSymbolInfo(ic).Symbol is IMethodSymbol im
                        && IsGodotPackedScene(im.ContainingType) && im.Name == "Instantiate"
                        || init is BinaryExpressionSyntax ae && ae.IsKind(SyntaxKind.AsExpression)
                        && Strip(ae.Left) is InvocationExpressionSyntax aic && m.GetSymbolInfo(aic).Symbol is IMethodSymbol aim
                        && IsGodotPackedScene(aim.ContainingType) && aim.Name == "Instantiate";
                    if (!isInst) continue;
                    if (!(m.GetDeclaredSymbol(v) is ILocalSymbol local)) continue;
                    var spawn = GodotSpawnLines(stmts, i, local, m);
                    f.SetInSpawn.UnionWith(spawn.Parts);
                    // Where it is in the world, once it's under another node (GodotSpawnLine)
                    if (!IsGodotBodyNode(local.Type) && spawn.Under.Any(part => part is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "GlobalPosition" or "GlobalRotation" } } }))
                        f.World = Max(f.World, Access.Read);
                }
            }
            model = saved;
            foreach (var isExpr in f.Code.DescendantNodesAndSelf().OfType<BinaryExpressionSyntax>())
            {
                if (!isExpr.IsKind(SyntaxKind.IsExpression)) continue;
                var lt = m.GetTypeInfo(isExpr.Left).Type;
                if (lt != null && (IsGodotEntityNode(lt) || IsIdentity(lt)))
                    f.World = Max(f.World, Access.Read);
            }
            foreach (var pat in f.Code.DescendantNodesAndSelf().OfType<IsPatternExpressionSyntax>())
            {
                var lt = m.GetTypeInfo(pat.Expression).Type;
                if (lt != null && (IsGodotEntityNode(lt) || IsIdentity(lt)))
                    f.World = Max(f.World, Access.Read);
            }
        }

        // A static entry has no implicit instance. Its bound node parameter still represents
        // the current entity, so physics access uses the same component as an instance call.
        ITypeSymbol GodotReceiverType(Facts f, ExpressionSyntax receiver) =>
            f.Identity ?? (f.Entry ? BoundOf(receiver, f)?.Type : null);

        // A node may have no placement code of its own, yet another node reads its Transform through the World.
        HashSet<INamedTypeSymbol> godotReferencedTransforms;

        // Where code names the place of a node whose class is a plain one's (SimulatedIdentity), its Transform's
        readonly List<(INamedTypeSymbol Of, Facts By, SyntaxNode At)> godotPlaces = new List<(INamedTypeSymbol, Facts, SyntaxNode)>();

        // The identity's facts' `place`: the first line of the simulation's that has a node of it by its Transform. The
        // build refuses the class on a physics body, whose place is its body's: that code would never run for it
        // (purr_build_csharp.gd, place_problems)
        string PlaceKey(INamedTypeSymbol identity, Func<string, string> path)
        {
            var first = godotPlaces.Where(p => p.By.Match && Same(p.Of, identity)).Select(p => p.At.GetLocation().GetLineSpan())
                .OrderBy(at => at.Path, StringComparer.Ordinal).ThenBy(at => at.StartLinePosition).Take(1).ToList();
            return first.Count == 0 ? "" : "      \"place\": { \"file\": " + Json(path(first[0].Path)) + ", \"line\": " + (first[0].StartLinePosition.Line + 1) + " },\n";
        }

        void GodotLearnMember(Facts f, ExpressionSyntax node, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (!IsGodotHost || symbol == null || f == null) return;
            if (f.SetInSpawn.Contains(node)) return;
            var owner = symbol.ContainingType;
            bool self = SelfEntity(receiver, f);
            var nodeType = self ? GodotReceiverType(f, receiver) : null;
            if (IsGodotNodeBase(owner))
            {
                if (symbol.Name == "Entity")
                    f.Entity |= self;
                else if (symbol.Name == "OwnerId")
                {
                    if (self) Asks(f, Access.Read);
                    else f.World = Max(f.World, Access.Read);
                }
                else if (symbol.Name == "Rewind")
                {
                    var asks = IsWritten(node) ? Access.Write : Access.Read;
                    if (!self) f.World = Max(f.World, asks);
                    else if (IsGodot3DBody(nodeType)) f.GodotBody3D = Max(f.GodotBody3D, asks);
                    else if (IsGodot2DBody(nodeType)) f.GodotBody2D = Max(f.GodotBody2D, asks);
                }
                return;
            }
            if (IsGodotProcessMode(symbol))
            {
                GodotLearnProcess(f, self, IsWritten(node));
                return;
            }
            // A vector's, a Rect2's or a Color's own parts are no node's
            if (!IsGodot(owner) || GodotValueTypes.ContainsKey(owner.Name)) return;
            if (GodotLearnHeldShape(f, node))
                return;
            if (owner.Name is "PhysicsRayQueryParameters3D" or "PhysicsRayQueryParameters2D"
                or "PhysicsShapeQueryParameters3D" or "PhysicsShapeQueryParameters2D"
                or "SphereShape3D" or "BoxShape3D" or "CapsuleShape3D"
                or "CircleShape2D" or "RectangleShape2D" or "CapsuleShape2D"
                or "Transform3D" or "Transform2D")
                return;
            if (GodotLearnVehicle(f, node, symbol, receiver, self) || receiver != null && GodotLearnShape(f, f.Model.GetTypeInfo(receiver).Type, IsWritten(node))
                || GodotLearnRay(f, node, symbol, receiver) || GodotLearnGround(f, symbol, receiver, node))
                return;

            if (self && nodeType != null)
            {
                string kind = GodotBodyKind(nodeType);
                bool write = IsWritten(node);
                var acc = write ? Access.Write : Access.Read;
                if (symbol.Name is "Position" or "GlobalPosition" or "Quaternion" or "Rotation" or "Basis" or "Scale" or "GlobalRotation" or "GlobalBasis"
                    || symbol.Name is "GlobalTransform" or "Transform" && !write)
                {
                    // The rotation in the world takes what is above the node, asked of the World (Godot.Hierarchy)
                    if (kind == "" && (symbol.Name is "GlobalRotation" or "GlobalBasis" || symbol.Name == "GlobalTransform" && !GodotOriginRead(node)))
                        Asks(f, Access.Read);
                    if (kind is "Dynamic3D" or "Static3D" or "Kinematic3D" or "Character3D" or "Area3D")
                        f.GodotBody3D = Max(f.GodotBody3D, acc);
                    else if (kind is "Dynamic2D" or "Static2D" or "Kinematic2D" or "Character2D" or "Area2D")
                        f.GodotBody2D = Max(f.GodotBody2D, acc);
                    else
                    {
                        f.Transform = Max(f.Transform, acc);
                        if (nodeType is INamedTypeSymbol plain) godotPlaces.Add((plain, f, node));
                    }
                }
                else if (symbol.Name is "LinearVelocity" or "AngularVelocity")
                {
                    if (kind is "Dynamic3D" or "Kinematic3D" or "Area3D")
                        f.GodotBody3D = Max(f.GodotBody3D, acc);
                    else if (kind is "Dynamic2D" or "Kinematic2D" or "Area2D")
                        f.GodotBody2D = Max(f.GodotBody2D, acc);
                }
                else if (symbol.Name == "Velocity" && kind == "Character3D")
                {
                    f.GodotChar3D = Max(f.GodotChar3D, acc);
                }
                else if (symbol.Name == "Velocity" && kind == "Character2D")
                {
                    f.GodotChar2D = Max(f.GodotChar2D, acc);
                }
                else if (symbol.Name is "CollisionLayer" or "CollisionMask")
                {
                    godotHasLayers = true;
                    f.GodotLayers = Max(f.GodotLayers, acc);
                    if (acc == Access.Write && symbol.Name == "CollisionMask") GodotOwnMask(f, kind);
                }
            }
            else if (receiver != null && (symbol.Name is "Position" or "GlobalPosition" or "Quaternion" or "Rotation" or "GlobalRotation" or "LinearVelocity" or "AngularVelocity"
                || symbol.Name == "Velocity" && GodotCharacterOf(f.Model.GetTypeInfo(receiver).Type) != null
                || GodotBasisPart(node, symbol) || GodotTransformWhole(node, symbol)))
            {
                f.World = Max(f.World, IsWritten(node) ? Access.Write : Access.Read);
                if ((symbol.Name is "Position" or "GlobalPosition" or "Quaternion" or "Rotation" or "GlobalRotation" || GodotBasisPart(node, symbol) || GodotTransformWhole(node, symbol))
                    && f.Model.GetTypeInfo(receiver).Type is INamedTypeSymbol other && IsIdentity(other) && GodotBodyKind(other) == "")
                {
                    (godotReferencedTransforms ??= new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default)).Add(other);
                    godotPlaces.Add((other, f, node));
                }
            }
            else if (receiver != null && symbol.Name is "CollisionLayer" or "CollisionMask")
            {
                godotHasLayers = true;
                f.World = Max(f.World, IsWritten(node) ? Access.Write : Access.Read);
            }
        }

        // A character's casts meet what its mask has: its component's too
        static void GodotOwnMask(Facts f, string kind)
        {
            if (kind == "Character3D") f.GodotChar3D = Access.Write;
            if (kind == "Character2D") f.GodotChar2D = Access.Write;
        }

        // The `Transform` of `Transform.Basis`
        static bool GodotBasisRead(SyntaxNode transform) =>
            transform.Parent is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Basis" } } } of && of.Expression == transform;

        // The `GlobalTransform` of `GlobalTransform.Origin`
        static bool GodotOriginRead(SyntaxNode transform) =>
            transform.Parent is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "Origin" } } } of && of.Expression == transform;

        // A node's `GlobalTransform` or `Transform` as code reads it whole, for a query or a local (Lowerer.Godot.Queries.cs)
        static bool GodotTransformWhole(SyntaxNode node, ISymbol symbol) =>
            symbol.ContainingType.Name is "Node3D" or "Node2D" && symbol.Name is "Transform" or "GlobalTransform" && !IsWritten(node);

        // A node's `Basis` or `GlobalBasis`, or the `Transform` of its `Transform.Basis`, as code reads it
        static bool GodotBasisPart(SyntaxNode node, ISymbol symbol) =>
            symbol.ContainingType.Name == "Node3D"
            && (symbol.Name is "Basis" or "GlobalBasis" || symbol.Name is "Transform" or "GlobalTransform" && GodotBasisRead(node));

        void GodotLearnCall(Facts f, InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsGodotHost || method == null || f == null) return;
            var owner = method.ContainingType;
            var receiver = ReceiverOf(call);
            bool self = SelfEntity(receiver, f);
            var nodeType = self ? GodotReceiverType(f, receiver) : null;

            if (IsGodotInput(owner))
            {
                f.ReadsDevices = true;
                f.DevicesAt ??= call;
                return;
            }
            if (IsPurr(owner, "Simulated") && method.Name is "Rewind3D" or "Rewind2D")
            {
                f.ViewTime = true;
                if (method.Name == "Rewind3D") Raise(ref f.Physics, Access.Read);
                else Raise(ref f.Physics2D, Access.Read);
                return;
            }
            if (!IsGodot(owner)) return;
            if (owner.Name is "PhysicsRayQueryParameters3D" or "PhysicsRayQueryParameters2D"
                or "PhysicsShapeQueryParameters3D" or "PhysicsShapeQueryParameters2D"
                or "SphereShape3D" or "BoxShape3D" or "CapsuleShape3D"
                or "CircleShape2D" or "RectangleShape2D" or "CapsuleShape2D"
                or "Transform3D" or "Transform2D")
                return;

            if (IsGodotCanProcess(method) || IsGodotProcessDeferred(call, method, f.Model))
            {
                GodotLearnProcess(f, self, method.Name == "SetDeferred");
                return;
            }
            if (GodotLearnShapeSearch(f, call) || receiver != null && GodotLearnShape(f, f.Model.GetTypeInfo(receiver).Type, method.Name == "SetDeferred")
                || GodotLearnRayCall(f, method, receiver, call) || GodotLearnGround(f, method, receiver, call))
                return;
            if (receiver != null && IsGodotWheel(f.Model.GetTypeInfo(receiver).Type))
            {
                f.World = Max(f.World, Access.Read);
                return;
            }
            if (method.Name == "GetRid")
            {
                if (self && nodeType != null) GodotLearnRid(f, call, nodeType);
                return;
            }
            if (IsGodotHierarchyCall(method) || method.Name == "AddSibling")
            {
                GodotLearnHierarchy(f, call, method, self);
                return;
            }
            if (IsGodotCollides(method))
            {
                GodotLearnCollides(f, call, method, self, nodeType);
                return;
            }
            if (method.Name == "QueueFree")
            {
                if (self) f.Entity = true;
                f.Alters = true;
                return;
            }
            if (method.Name is "ApplyCentralImpulse" or "ApplyImpulse" or "ApplyCentralForce" or "ApplyForce" or "ApplyTorque" or "ApplyTorqueImpulse")
            {
                bool needsTime = method.Name is "ApplyCentralForce" or "ApplyForce" or "ApplyTorque";
                if (needsTime) f.Time = true;
                if (self && nodeType != null)
                {
                    if (IsGodot3DBody(nodeType)) f.GodotBody3D = Access.Write;
                    else if (IsGodot2DBody(nodeType)) f.GodotBody2D = Access.Write;
                }
                else
                    f.World = Access.Write;
                return;
            }
            if (method.Name == "GetGravity")
            {
                if (self && IsGodotCharacter3D(nodeType)) Raise(ref f.Physics, Access.Read);
                else if (self && IsGodotCharacter2D(nodeType)) Raise(ref f.Physics2D, Access.Read);
                return;
            }
            if (method.Name is "MoveAndSlide" or "IsOnFloor" or "IsOnWall" or "IsOnCeiling" or "IsOnFloorOnly" or "IsOnWallOnly" or "IsOnCeilingOnly" or "GetFloorNormal" or "GetWallNormal" or "GetPlatformVelocity")
            {
                if (self && IsGodotCharacter3D(nodeType))
                {
                    if (method.Name == "MoveAndSlide")
                    {
                        f.GodotBody3D = Access.Write;
                        f.GodotChar3D = Access.Write;
                        Raise(ref f.Physics, Access.Read);
                        f.Time = true;
                    }
                    else
                    {
                        f.GodotChar3D = Max(f.GodotChar3D, Access.Read);
                    }
                }
                else if (self && IsGodotCharacter2D(nodeType))
                {
                    if (method.Name == "MoveAndSlide")
                    {
                        f.GodotBody2D = Access.Write;
                        f.GodotChar2D = Access.Write;
                        Raise(ref f.Physics2D, Access.Read);
                        f.Time = true;
                    }
                    else
                    {
                        f.GodotChar2D = Max(f.GodotChar2D, Access.Read);
                    }
                }
                return;
            }
            if (method.Name is "SetCollisionLayerValue" or "SetCollisionMaskValue" or "GetCollisionLayerValue" or "GetCollisionMaskValue")
            {
                godotHasLayers = true;
                bool write = method.Name.StartsWith("Set", StringComparison.Ordinal);
                if (self)
                {
                    f.GodotLayers = Max(f.GodotLayers, write ? Access.Write : Access.Read);
                    if (method.Name == "SetCollisionMaskValue") GodotOwnMask(f, GodotBodyKind(nodeType));
                }
                else
                    f.World = Max(f.World, write ? Access.Write : Access.Read);
                return;
            }
            if (owner.Name == "PhysicsDirectSpaceState3D")
            {
                Raise(ref f.Physics, Access.Read);
                if (self && IsGodot3DBody(nodeType)) f.GodotBody3D = Max(f.GodotBody3D, Access.Read);
                return;
            }
            if (owner.Name == "PhysicsDirectSpaceState2D")
            {
                Raise(ref f.Physics2D, Access.Read);
                if (self && IsGodot2DBody(nodeType)) f.GodotBody2D = Max(f.GodotBody2D, Access.Read);
                return;
            }
        }

        // ---- Body / character / layers bindings in Purr signatures ----

        void GodotAddBindings(Facts f, List<string> list, bool entry) =>
            GodotEachBinding(f, (type, name, use) => list.Add((use == Access.Write ? "mut " : "") + type + " " + name));

        void GodotEachBinding(Facts f, Action<string, string, Access> bind)
        {
            if (!IsGodotHost || f == null) return;
            if (f.GodotBody3D != Access.None) bind("Box3D.Body", "body", f.GodotBody3D);
            if (f.GodotBody2D != Access.None) bind("Box2D.Body", "body", f.GodotBody2D);
            if (f.GodotChar3D != Access.None) bind("Godot.Character3D", "character", f.GodotChar3D);
            if (f.GodotChar2D != Access.None) bind("Godot.Character2D", "character", f.GodotChar2D);
            if (f.GodotVehicle != Access.None) bind("Vehicles.Vehicle", "vehicle", f.GodotVehicle);
            if (f.GodotLayers != Access.None) bind("Godot.Layers", "layers", f.GodotLayers);
            if (f.GodotLayers == Access.Write)
            {
                string box = IsGodot2DBody(f.Identity) ? "Box2D" : IsGodot3DBody(f.Identity) ? "Box3D" : (godotHas2D ? "Box2D" : "Box3D");
                bind(box + ".CollisionFilter", "filter", Access.Write);
            }
        }

        // ---- Node3D / Node2D / Body member reads & writes ----

        string GodotBasisAxis(ExpressionSyntax basisExpr, string axis)
        {
            if (!IsGodotHost || code == null || !GodotBasisOf(basisExpr, out var node, out bool global)) return null;
            string rot = global ? GodotWorldRotationExpr(node, basisExpr) : GodotRotationExpr(node, basisExpr);
            if (rot == null) return null;
            string unit = axis == "X" ? "float3(1, 0, 0)" : axis == "Y" ? "float3(0, 1, 0)" : "float3(0, 0, 1)";
            return "Math.Rotate(" + rot + ", " + unit + ")";
        }

        // Whose basis an expression is, and whether in the world: a node's `Basis` or `GlobalBasis`, or `Transform.Basis`
        // or `GlobalTransform.Basis`. `node` is null for the code's own, unnamed
        bool GodotBasisOf(ExpressionSyntax e, out ExpressionSyntax node, out bool global)
        {
            node = null;
            global = false;
            e = Strip(e);
            var symbol = model.GetSymbolInfo(e).Symbol;
            if (symbol is IFieldSymbol { Name: "Basis" } && IsGodot(symbol.ContainingType) && symbol.ContainingType.Name == "Transform3D")
            {
                e = Strip(ReceiverOf(e));
                symbol = model.GetSymbolInfo(e).Symbol;
                if (!(symbol?.Name is "Transform" or "GlobalTransform")) return false;
            }
            else if (!(symbol?.Name is "Basis" or "GlobalBasis"))
                return false;
            if (!(symbol is IPropertySymbol { IsStatic: false }) || !IsGodot(symbol.ContainingType) || symbol.ContainingType.Name != "Node3D")
                return false;
            node = ReceiverOf(e);
            global = symbol.Name.StartsWith("Global", StringComparison.Ordinal);
            return true;
        }

        // `Transform.Basis * v`: a direction turned as the node is, and scaled as it is (a body's place has no scale). Null
        // for a basis that is no node's
        string GodotBasisTimes(ExpressionSyntax basis, ExpressionSyntax vector)
        {
            if (!IsGodotHost || code == null || !GodotBasisOf(basis, out var node, out bool global)) return null;
            string v = Expression(vector);
            bool self = SelfEntity(node, code);
            if (self ? code.GodotBody3D != Access.None : HasBody3D(model.GetTypeInfo(node).Type))
                return "Math.Rotate(" + GodotRotationExpr(node, basis) + ", " + v + ")";
            if (global)
                return "Math.Rotate(" + TheWorld(basis) + ".LocalToWorld(" + (self ? OwnEntity(basis) : EntityText(node)) + "), " + v + ")";
            string place = self ? code.TransformName : GodotTransformRead(node, basis, EntityText(node));
            return Use("GodotBasis",
                "// Godot's Node3D.Basis times a direction: scaled, then turned\n" +
                "float3 GodotBasis(Transform transform, float3 v)\n" +
                "{\n" +
                "    return Math.Rotate(transform.localRotation, transform.localScale * v);\n" +
                "}\n") + "(" + place + ", " + v + ")";
        }

        // A read in the RHS of an Edit sees the component already bound there. Only
        // match repeatable receivers, so two calls that look alike still run twice.
        (string component, string entity, string label) godotEdit;

        string GodotRead(string component, ExpressionSyntax receiver, SyntaxNode at, string entity)
        {
            if (godotEdit.component == component && godotEdit.entity == entity && Path(receiver) != null)
                return godotEdit.label;
            return TheWorld(at) + ".Get<" + component + ">(" + entity + ")";
        }

        // Where the match has how a character goes, null for any other node
        static string GodotCharacterOf(ITypeSymbol node) => GodotBodyKind(node) switch
        {
            "Character3D" => "Godot.Character3D",
            "Character2D" => "Godot.Character2D",
            _ => null,
        };

        string GodotTransformRead(ExpressionSyntax receiver, SyntaxNode at, string entity) => GodotRead("Transform", receiver, at, entity);

        // The value a member of another entity's `component` is given, as the Edit named `label` has it
        string GodotEditValue(ExpressionSyntax value, string component, string entity, string label)
        {
            var outer = godotEdit;
            godotEdit = (component, entity, label);
            try { return Expression(value); }
            finally { godotEdit = outer; }
        }

        string GodotRotationExpr(ExpressionSyntax receiver, SyntaxNode at)
        {
            if (SelfEntity(receiver, code))
            {
                if (code.GodotBody3D != Access.None) return "body.rotation";
                if (code.Transform != Access.None) return code.TransformName + ".localRotation";
                return "quaternion.identity";
            }
            if (receiver != null)
            {
                var rtype = model.GetTypeInfo(receiver).Type;
                string ent = EntityText(receiver);
                if (HasBody3D(rtype)) return GodotRead("Box3D.Body", receiver, at, ent) + ".rotation";
                return GodotTransformRead(receiver, at, ent) + ".localRotation";
            }
            return null;
        }

        // A node's rotation in the world: a body's is its own; a Transform's is what is above it (world.ParentToWorld),
        // then its own localRotation, as Unity's transform.rotation is lowered (Identity.Places).
        string GodotWorldRotationExpr(ExpressionSyntax receiver, SyntaxNode at)
        {
            if (SelfEntity(receiver, code))
            {
                if (code.GodotBody3D != Access.None) return "body.rotation";
                if (code.Transform == Access.None) return "quaternion.identity";
                return "Math.Mul(" + UnityRotationOf() + "(" + TheWorld(at) + ".ParentToWorld(" + OwnEntity(at) + ")), " + code.TransformName + ".localRotation)";
            }
            if (receiver != null)
            {
                var rtype = model.GetTypeInfo(receiver).Type;
                string ent = EntityText(receiver);
                if (HasBody3D(rtype)) return GodotRead("Box3D.Body", receiver, at, ent) + ".rotation";
                return "Math.Mul(" + UnityRotationOf() + "(" + TheWorld(at) + ".ParentToWorld(" + ent + ")), " + GodotTransformRead(receiver, at, ent) + ".localRotation)";
            }
            return null;
        }

        // `GlobalPosition = v;` of the code's own 2D node with no body: Purr's Transform takes the whole place, in 3D. Null
        // for anything else.
        string GodotFlatPlaceAssignment(AssignmentExpressionSyntax a)
        {
            if (!IsGodotHost || code == null || !(model.GetSymbolInfo(Strip(a.Left)).Symbol is IPropertySymbol p)
                || p.Name != "GlobalPosition" || p.ContainingType.Name != "Node2D" || !IsGodot(p.ContainingType))
                return null;
            var of = Strip(a.Left) is MemberAccessExpressionSyntax m ? m.Expression : null;
            if (!SelfEntity(of, code) || !IsGodotFlat(GodotReceiverType(code, of)))
                return null;
            string place = code.TransformName + ".position", value = Expression(a.Right);
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                value = place + ".xy " + a.OperatorToken.Text.TrimEnd('=') + " (" + value + ")";
            return place + " = " + "Godot.Place(" + value + ")";
        }

        // `Rotation = v;` and `GlobalRotation = v;` of the code's own 3D node: Godot's angles (radians, Y then X then Z,
        // as quaternion.Euler takes them) made a rotation, under the parent or in the world. Null for anything else.
        string GodotRotationAssignment(AssignmentExpressionSyntax a)
        {
            if (!IsGodotHost || code == null || !(model.GetSymbolInfo(Strip(a.Left)).Symbol is IPropertySymbol p)
                || !IsGodot(p.ContainingType) || !(p.ContainingType.Name is "Node3D" or "Node2D") || !(p.Name is "Rotation" or "GlobalRotation"))
                return null;
            bool flat = p.ContainingType.Name == "Node2D";
            var of = Strip(a.Left) is MemberAccessExpressionSyntax m ? m.Expression : null;
            if (!SelfEntity(of, code))
                return null;
            var nodeType = GodotReceiverType(code, of);
            if (nodeType == null) return null;
            string kind = GodotBodyKind(nodeType);
            bool body = kind != "";
            // A 2D body's angle is a number, set as any other
            if (flat && body)
                return null;
            string target = body ? "body.rotation" : code.TransformName + ".localRotation";
            string value = Expression(a.Right);
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression))
            {
                if (p.Name == "GlobalRotation" && !body || !(a.IsKind(SyntaxKind.AddAssignmentExpression) || a.IsKind(SyntaxKind.SubtractAssignmentExpression)))
                    return RefuseAt(a, "PCS0515", $"Set all of `{a.Left}` at once: `{a.Left} = ...;`. Calculate the new angles first.");
                value = GodotOwnProperty(a.Left, "Rotation") + " " + (a.IsKind(SyntaxKind.AddAssignmentExpression) ? "+" : "-") + " (" + value + ")";
            }
            string turned = (flat ? "Godot.Turn" : "quaternion.Euler") + "(" + value + ")";
            if (p.Name == "GlobalRotation" && !body)
                turned = flat ? "Godot.TurnUnder(" + TheWorld(a) + ".ParentToWorld(" + OwnEntity(a) + "), " + value + ")" : "Math.Mul(Math.Inverse(" + UnityRotationOf() + "(" + TheWorld(a) + ".ParentToWorld(" + OwnEntity(a) + "))), " + turned + ")";
            return target + " = " + turned;
        }

        // A simulated node's Alive is the same presence test as node != null. A game's own Alive is just a field.
        bool IsGodotAlive(MemberAccessExpressionSyntax access) =>
            IsGodotHost && access.Name.Identifier.ValueText == "Alive"
            && ModelOf(access).GetSymbolInfo(access).Symbol is IPropertySymbol property && IsGodotNodeBase(property.ContainingType);

        string GodotNodeName(IdentifierNameSyntax id, ISymbol symbol)
        {
            if (!IsGodotHost || code == null) return null;
            var owner = symbol.ContainingType;
            if (IsGodotNodeBase(owner))
            {
                switch (symbol.Name)
                {
                    case "Entity": return code.Own ?? RefuseAt(id, "PCS0513", "`Entity` can only be used in an identity's method.");
                    case "Alive": return "true";
                    case "OwnerId": return TheWorld(id) + ".Get<Owner>(" + OwnEntity(id) + ").player";
                    case "IsOwner": return IsOwnerRefused(id);
                    case "Rewind": return "body.rewind";
                }
            }
            if (!IsGodot(owner) || symbol.IsStatic) return null;
            return GodotOwnProperty(id, symbol.Name);
        }

        // Node3D uses the same signed Y-X-Z radians as Quaternion.GetEuler().
        string GodotRotationAngles(string rotation) =>
            "Godot.Euler(" + rotation + ")";

        string GodotOwnProperty(SyntaxNode at, string name)
        {
            if (code == null) return null;
            var nodeType = GodotReceiverType(code, (at as MemberAccessExpressionSyntax)?.Expression);
            if (nodeType == null) return null;
            string kind = GodotBodyKind(nodeType);
            bool is3D = kind is "Dynamic3D" or "Static3D" or "Kinematic3D" or "Character3D" or "Area3D";
            bool is2D = kind is "Dynamic2D" or "Static2D" or "Kinematic2D" or "Character2D" or "Area2D";
            bool flat = IsGodotFlat(nodeType);
            if (GodotSaid.TryGetValue(name, out var said) && IsGodotCar(nodeType))
                return at is ExpressionSyntax told && IsWritten(told) ? GodotVehicleWritten(told, name) : "vehicle." + said.Field;
            switch (name)
            {
                case "Position":
                case "GlobalPosition":
                    if (is3D || is2D) return "body.position";
                    // `Position` is the node's place under its parent; `GlobalPosition` its place in the world, which
                    // Purr's Transform reads and sets as `position` (set: worked out again under the parent)
                    return code.TransformName + (name == "GlobalPosition" ? ".position" : ".localPosition") + (flat ? ".xy" : "");
                case "Quaternion":
                    if (is3D) return "body.rotation";
                    return code.TransformName + ".localRotation";
                case "Rotation":
                    if (is2D) return "body.angle";
                    if (flat) return "Godot.Angle(" + code.TransformName + ".localRotation)";
                    return GodotRotationAngles(is3D ? "body.rotation" : code.TransformName + ".localRotation");
                case "GlobalRotation":
                    if (is2D) return "body.angle";
                    if (flat) return "Godot.GlobalAngle(" + TheWorld(at) + ".ParentToWorld(" + OwnEntity(at) + "), " + code.TransformName + ")";
                    return GodotRotationAngles(is3D ? "body.rotation" : GodotWorldRotationExpr(null, at));
                case "Scale":
                    if (kind != "")
                        return RefuseAt(at, "PGC0003", "`Scale` of a physics body isn't part of the match. To resize it, " + (kind.StartsWith("Dynamic", StringComparison.Ordinal) || kind.StartsWith("Character", StringComparison.Ordinal)
                            ? "give it a collision shape of each size, and set `Disabled` on all but the one it has now."
                            : "put it under a SimulatedIdentity and scale that: the body goes with it."));
                    return code.TransformName + ".localScale" + (flat ? ".xy" : "");
                case "LinearVelocity":
                    if (is3D || is2D) return "body.velocity";
                    break;
                case "AngularVelocity":
                    if (is3D) return "body.angularVelocity";
                    if (is2D) return "body.spin";
                    break;
                case "Velocity":
                    if (kind == "Character3D" || kind == "Character2D") return "character.velocity";
                    break;
                case "CollisionLayer":
                    return "int(layers.layer)";
                case "CollisionMask":
                    return "int(layers.mask)";
            }
            return null;
        }

        string GodotNodeMember(ExpressionSyntax m, ISymbol symbol)
        {
            if (!IsGodotHost || symbol == null) return null;
            var owner = symbol.ContainingType;
            // Events.PlayerJoined.Rejoined -> .rejoined
            if (IsPurrApi(owner) && owner.Name == "PlayerJoined" && symbol.Name == "Rejoined")
                return Expression(ReceiverOf(m)) + ".rejoined";
            // Events.PlayerJoined.Player / Events.PlayerLeft.Player -> .player
            if (IsPurrApi(owner) && (owner.Name == "PlayerJoined" || owner.Name == "PlayerLeft") && symbol.Name == "Player")
                return Expression(ReceiverOf(m)) + ".player";
            // Events.Disconnected.Reason, .Message -> .reason, .message
            if (IsPurrApi(owner) && owner.Name == "Disconnected" && symbol.Name is "Reason" or "Message")
                return Expression(ReceiverOf(m)) + (symbol.Name == "Reason" ? ".reason" : ".message");
            // this.Position / other.Position / other.OwnerId / other.IsOwner / other.Entity
            if (IsGodotNodeBase(owner) && !symbol.IsStatic)
            {
                bool self = code != null && SelfEntity(ReceiverOf(m), code);
                switch (symbol.Name)
                {
                    case "IsOwner": return IsOwnerRefused(m);
                    case "Alive": return self ? "true" : IsThere(ReceiverOf(m), true)
                        ?? RefuseAt(m, "PCS0521", "Read `Alive` on a node of a concrete simulated class, such as a field typed as your own node script.");
                    case "Entity": return self ? code.Own : EntityText(ReceiverOf(m));
                    case "OwnerId":
                        return TheWorld(m) + ".Get<Owner>(" + (self ? OwnEntity(m) : EntityText(ReceiverOf(m))) + ").player";
                    case "Rewind":
                        return self ? "body.rewind" : GodotRead(HasBody2D(model.GetTypeInfo(ReceiverOf(m)).Type) ? "Box2D.Body" : "Box3D.Body", ReceiverOf(m), m, EntityText(ReceiverOf(m))) + ".rewind";
                }
            }
            if (GodotProcessRead(m, symbol) is string turned)
                return turned;
            if (GodotShapeSizeRead(m) is string sized)
                return sized;
            if (GodotQueryPart(m) is string part)
                return part;
            if (IsGodot(owner) && !symbol.IsStatic && code != null)
            {
                if (SelfEntity(ReceiverOf(m), code))
                    return GodotOwnProperty(m, symbol.Name);
                // Another entity's Godot node property (`other.Position`, `other.LinearVelocity`, etc.)
                var rtype = model.GetTypeInfo(ReceiverOf(m)).Type;
                if (IsIdentity(rtype) || IsGodotEntityNode(rtype))
                {
                    string ent = EntityText(ReceiverOf(m));
                    if (IsGodotWheel(rtype))
                        return GodotWheelMember(m, symbol.Name, ent);
                    if (IsGodotShape(rtype))
                        return GodotShapeMember(m, symbol.Name, rtype, ent);
                    if ((GodotRayMember(m, symbol, ent) ?? GodotGroundMember(m, symbol, ent)) is string its)
                        return its;
                    if (GodotSaid.TryGetValue(symbol.Name, out var said) && IsGodotCar(rtype))
                        return IsWritten(m) ? GodotVehicleWritten(m, symbol.Name) : TheWorld(m) + ".Get<Vehicles.Vehicle>(" + ent + ")." + said.Field;
                    bool b3 = HasBody3D(rtype), b2 = HasBody2D(rtype);
                    bool flat = !b2 && IsGodotFlat(rtype);
                    switch (symbol.Name)
                    {
                        case "Position":
                        case "GlobalPosition":
                            if (b3) return GodotRead("Box3D.Body", ReceiverOf(m), m, ent) + ".position";
                            if (b2) return GodotRead("Box2D.Body", ReceiverOf(m), m, ent) + ".position";
                            // Its place in the world: what is above it, times its own (Purr's `position` of a Transform it holds)
                            if (symbol.Name == "GlobalPosition") return TheWorld(m) + ".LocalToWorld(" + ent + ").c3" + (flat ? ".xy" : ".xyz");
                            return GodotTransformRead(ReceiverOf(m), m, ent) + ".localPosition" + (flat ? ".xy" : "");
                        case "Rotation":
                        case "GlobalRotation":
                            if (b2) return GodotRead("Box2D.Body", ReceiverOf(m), m, ent) + ".angle";
                            if (b3) return GodotRotationAngles(GodotRead("Box3D.Body", ReceiverOf(m), m, ent) + ".rotation");
                            // (a flipped 2D node's, or one's under one, is told by where its x axis points)
                            if (flat && symbol.Name == "GlobalRotation")
                                return "Godot.GlobalAngle(" + TheWorld(m) + ".ParentToWorld(" + ent + "), " + GodotTransformRead(ReceiverOf(m), m, ent) + ")";
                            var turn = symbol.Name == "Rotation" ? GodotRotationExpr(ReceiverOf(m), m) : GodotWorldRotationExpr(ReceiverOf(m), m);
                            return flat ? "Godot.Angle(" + turn + ")" : GodotRotationAngles(turn);
                        case "Quaternion":
                            if (b3) return GodotRead("Box3D.Body", ReceiverOf(m), m, ent) + ".rotation";
                            return GodotTransformRead(ReceiverOf(m), m, ent) + ".localRotation";
                        case "LinearVelocity":
                            if (b3) return GodotRead("Box3D.Body", ReceiverOf(m), m, ent) + ".velocity";
                            if (b2) return GodotRead("Box2D.Body", ReceiverOf(m), m, ent) + ".velocity";
                            break;
                        case "AngularVelocity":
                            if (b3) return GodotRead("Box3D.Body", ReceiverOf(m), m, ent) + ".angularVelocity";
                            if (b2) return GodotRead("Box2D.Body", ReceiverOf(m), m, ent) + ".spin";
                            break;
                        case "Velocity":
                            if (GodotCharacterOf(rtype) is string walks) return GodotRead(walks, ReceiverOf(m), m, ent) + ".velocity";
                            break;
                        case "CollisionLayer":
                            return "int(" + TheWorld(m) + ".Get<" + "Godot.Layers>(" + ent + ").layer)";
                        case "CollisionMask":
                            return "int(" + TheWorld(m) + ".Get<" + "Godot.Layers>(" + ent + ").mask)";
                    }
                }
            }
            return null;
        }

        // ---- Godot calls on nodes (QueueFree, Apply*, CharacterBody2D, Layers, Queries, Input, Authority) ----

        // What any Godot node has, asked of a child node that is a part of the one above it in the match, a PurrAnimator or an
        // agent: said, null for any other type
        string GodotPartRefused(ExpressionSyntax at, ITypeSymbol type, ExpressionSyntax receiver) =>
            !IsPurrAnimator(type) && !IsAgent(type) ? null
                : RefuseAt(at, "PGC0003", $"`{Brief(at)}` asks for a node that the match doesn't have: `{receiver}` is a part of the simulated node above it, and is there as long as that is. Ask that node instead"
                    + (at is InvocationExpressionSyntax { Expression: MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "QueueFree" } } } } ? ", which frees both: `QueueFree()`." : "."));

        string GodotNodeCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsGodotHost || method == null) return null;
            var owner = method.ContainingType;
            // A spawn is written line by line (GodotSpawnLine) before its expression is lowered.
            if (method.Name == "Instantiate" && IsGodotPackedScene(owner))
                return RefuseAt(call, "PGC0003", GodotSpawnAdvice);
            var receiver = ReceiverOf(call);
            bool self = code != null && SelfEntity(receiver, code);

            if (GodotMadeChild(call) is ILocalSymbol made)
                return godotChildrenTold.Add(call) ? RefuseAt(call, "PCS0524", GodotUnderMade(made, call.Expression)) : "default";
            if (receiver != null && IsGodot(owner) && GodotPartRefused(call, model.GetTypeInfo(receiver).Type, receiver) is string part)
                return part;
            if (GodotProcessCall(call, method) is string turned)
                return turned;
            if (receiver != null && code != null && IsGodot(owner) && IsGodotWheel(model.GetTypeInfo(receiver).Type)
                && GodotWheelCall(call, method, receiver) is string wheel)
                return wheel;
            if (IsGodotShapeSearch(method))
                return GodotShapeSearch(call, method);
            if (receiver != null && code != null && IsGodot(owner) && IsGodotShape(model.GetTypeInfo(receiver).Type))
                return GodotShapeCall(call, method, receiver);
            if (receiver != null && code != null && (GodotRayCall(call, method, receiver) ?? GodotGroundCall(call, method, receiver)) is string asked)
                return asked;

            // Reparent, GetParent, GetChildCount, GetChild, AddChild of a node there is (Godot.Hierarchy)
            if (GodotHierarchyCall(call, method) is string placed)
                return placed;

            if (IsGodotCollision(owner))
                return GodotCollisionRead(call, method);
            if (IsGodotCollides(method))
                return GodotCollidesCall(call, method, self, self ? GodotReceiverType(code, receiver) : null);

            if (IsGodot(owner) && method.Name == "SetMultiplayerAuthority")
                return RefuseAt(call, "PGC0004",
                    "`SetMultiplayerAuthority` isn't supported in simulated code. Use `GiveOwnership(player)` or `RemoveOwnership()`.");

            if (IsGodot(owner) && method.Name == "QueueFree")
            {
                if (self) return OwnEntity(call) + ".Destroy()";
                return EntityText(receiver) + ".Destroy()";
            }

            if (IsGodot(owner) && method.Name is ("ApplyCentralImpulse" or "ApplyImpulse" or "ApplyCentralForce" or "ApplyForce" or "ApplyTorque" or "ApplyTorqueImpulse"))
                return GodotPush(call, receiver, method, self);

            if (IsGodot(owner) && method.Name is "MoveAndSlide" or "IsOnFloor" or "IsOnWall" or "IsOnCeiling" or "IsOnFloorOnly" or "IsOnWallOnly" or "IsOnCeilingOnly" or "GetFloorNormal" or "GetWallNormal" or "GetPlatformVelocity" or "GetGravity")
            {
                bool char3D = self && IsGodotCharacter3D(GodotReceiverType(code, receiver));
                bool char2D = self && IsGodotCharacter2D(GodotReceiverType(code, receiver));
                if (!char3D && !char2D)
                    return RefuseAt(call, "PGC0003",
                        $"`{method.Name}()` can only be called on this entity's own `SimulatedCharacterBody3D` or `SimulatedCharacterBody2D`.");
                switch (method.Name)
                {
                    case "MoveAndSlide":
                        return "Godot.MoveAndSlide(" + (char3D ? code.PhysicsName : code.Physics2DName) + ", body, character, " + code.TimeName + ".dt)";
                    case "IsOnFloor": return "character.onFloor";
                    case "IsOnWall": return "character.onWall";
                    case "IsOnCeiling": return "character.onCeiling";
                    case "IsOnFloorOnly": return "(character.onFloor && !character.onWall && !character.onCeiling)";
                    case "IsOnWallOnly": return "(character.onWall && !character.onFloor && !character.onCeiling)";
                    case "IsOnCeilingOnly": return "(character.onCeiling && !character.onFloor && !character.onWall)";
                    case "GetFloorNormal": return "character.floorNormal";
                    case "GetWallNormal": return "character.wallNormal";
                    case "GetPlatformVelocity": return "character.floorVelocity";
                    // The match's, which the bake sets to the project's
                    case "GetGravity": return (char3D ? code.PhysicsName : code.Physics2DName) + ".gravity";
                }
            }

            if (IsGodot(owner) && method.Name is "SetCollisionLayerValue" or "SetCollisionMaskValue" or "GetCollisionLayerValue" or "GetCollisionMaskValue")
            {
                var args = call.ArgumentList.Arguments;
                var layerConst = model.GetConstantValue(args[0].Expression);
                if (!layerConst.HasValue || !(layerConst.Value is int layerNum) || layerNum < 1 || layerNum > 32)
                    return RefuseAt(call, "PGC0003", $"`{method.Name}` needs a constant layer number from 1 to 32.");
                string bit = "0x" + (1L << (layerNum - 1)).ToString("X", CultureInfo.InvariantCulture);
                string prop = method.Name.Contains("Layer") ? "layer" : "mask";
                if (method.Name.StartsWith("Get", StringComparison.Ordinal))
                {
                    string targetExpr = self ? $"layers.{prop}" : $"{TheWorld(call)}.Get<Godot.Layers>({EntityText(receiver)}).{prop}";
                    return "((" + targetExpr + " & " + bit + ") != 0)";
                }
                var valConst = model.GetConstantValue(args[1].Expression);
                if (!valConst.HasValue || !(valConst.Value is bool on))
                    return RefuseAt(call, "PGC0003", $"`{method.Name}` needs a constant `true` or `false`.");
                return on ? $"layers.{prop} = layers.{prop} | {bit}" : $"layers.{prop} = layers.{prop} & ~{bit}";
            }

            if (IsPurr(owner, "Wait") && method.Name == "NextTick")
                return "Wait.Ticks(1)";

            return null;
        }

        // ---- Godot await ToSignal(...) ----

        string GodotAwait(AwaitExpressionSyntax wait)
        {
            if (!IsGodotHost) return null;
            if (!(Strip(wait.Expression) is InvocationExpressionSyntax call)) return null;
            if (!(model.GetSymbolInfo(call).Symbol is IMethodSymbol method) || !IsGodot(method.ContainingType) || method.Name != "ToSignal")
                return null;
            if (call.ArgumentList.Arguments.Count != 2)
                return RefuseAt(wait, "PGC0003", "`ToSignal` can only wait for `GetTree().CreateTimer(seconds)` (`Timeout`) or `GetTree()` (`PhysicsFrame`) in simulated code.");
            var src = Strip(call.ArgumentList.Arguments[0].Expression);
            var sig = Strip(call.ArgumentList.Arguments[1].Expression);
            string sigText = sig.ToString();
            if (src is InvocationExpressionSyntax srcCall && model.GetSymbolInfo(srcCall).Symbol is IMethodSymbol sm && IsGodot(sm.ContainingType))
            {
                if (sm.Name == "CreateTimer" && srcCall.ArgumentList.Arguments.Count >= 1 && (sigText.Contains("Timeout") || sigText.Contains("timeout")))
                {
                    // The match's seconds, which its time scale slows, or the ticks' own with Godot's `ignoreTimeScale`
                    var given = srcCall.ArgumentList.Arguments;
                    ExpressionSyntax Given(int parameter) => given
                        .Where((a, i) => (a.NameColon == null ? i : sm.Parameters.ToList().FindIndex(p => p.Name == a.NameColon.Name.Identifier.ValueText)) == parameter)
                        .Select(a => a.Expression).FirstOrDefault();
                    var ignoring = Given(3) is ExpressionSyntax asked ? model.GetConstantValue(asked) : new Optional<object>(false);
                    if (!(ignoring.HasValue && ignoring.Value is bool unscaled))
                        return RefuseAt(Given(3), "PGC0003", "Write `true` or `false` for the timer's `ignoreTimeScale`: `GetTree().CreateTimer(1.0, ignoreTimeScale: true)` waits at normal speed whatever `Match.TimeScale` is.");
                    // Godot's own parameter is a `double`, and a wait's seconds are a `float`
                    string seconds = model.GetConstantValue(Given(0)) is { HasValue: true, Value: double written } ? Fractional(Number(written, true))
                        : model.GetTypeInfo(Given(0)).Type?.SpecialType == SpecialType.System_Double ? "float(" + Expression(Given(0)) + ")"
                        : Expression(Given(0));
                    return "await Wait." + (unscaled ? "UnscaledSeconds(" : "Seconds(") + seconds + ")";
                }
                if (sm.Name == "GetTree" && (sigText.Contains("PhysicsFrame") || sigText.Contains("physics_frame")))
                {
                    return "await Wait.Steps(1)";
                }
            }
            return RefuseAt(wait, "PGC0003",
                "`ToSignal` can't wait for this in simulated code. Use `await Wait.Seconds(seconds)` or `await Wait.Ticks(1)`.");
        }

        // ---- PackedScene.Instantiate<T>(), what the node is made with, and AddSibling/AddChild ----
        const string GodotSpawnAdvice = "Use the spawning node's exported PackedScene field directly. In each branch, declare a new local with `var node = Scene.Instantiate<T>();`, set its properties, then call `AddSibling(node);` or `AddChild(node);` in that block.";

        // The lines of a block, or of a `case`
        static SyntaxList<StatementSyntax> StatementsIn(SyntaxNode at) =>
            at is BlockSyntax block ? block.Statements : at is SwitchSectionSyntax section ? section.Statements : default;

        // Only reached for an attachment no spawn has (GodotPlan): in a loop, or of a local that is given its node in another line
        string GodotUnfinishedSpawn(InvocationExpressionSyntax attach, string name)
        {
            string node = attach.ArgumentList.Arguments.Count > 0 ? Short(attach.ArgumentList.Arguments[0].Expression) : "node";
            return Refused(attach, $"`{Short(attach)}` can't be matched to the `Instantiate` that makes the node. Write `var {node} = Scene.Instantiate<T>();` and `{name}({node});` in the same block, or `{name}({node});` in a branch of it, and not in a loop inside it.");
        }

        // A node that is being made, from its `Instantiate` to its Spawn
        sealed class GodotMaking
        {
            public GodotSpawn Lines;
            public LocalDeclarationStatementSyntax From;
            public ILocalSymbol Local;
            public INamedTypeSymbol Type;
            public ExpressionSyntax Scene;
            public int Id;
            public bool Refused;                                                             // (said, so nothing more is of its lines)
            public readonly List<GodotMadeWith> Said = new List<GodotMadeWith>();                    // What it's made with, by the lines so far
            public readonly List<StatementSyntax> There = new List<StatementSyntax>();       // Where its Spawn is written
            public readonly HashSet<StatementSyntax> Taken = new HashSet<StatementSyntax>(); // Lines after the one that adds it, in its Spawn
        }

        // What a line says a node is made with: `Name` is a field's of `Of`, or one of the Spawn's own ("position")
        sealed class GodotMadeWith
        {
            public StatementSyntax At;
            public INamedTypeSymbol Of;
            public string Name, Text;
            public ITypeSymbol Type;
            public Func<string, string> As;   // (from what the line gives it to what the Spawn takes)
            public bool Steady;               // It's the same wherever it is written
        }

        readonly Dictionary<LocalDeclarationStatementSyntax, GodotMaking> godotMaking = new Dictionary<LocalDeclarationStatementSyntax, GodotMaking>();

        // Whether a line runs only once `earlier` has, which is in the same lines or in those around them
        static bool FollowsIn(StatementSyntax line, StatementSyntax earlier) =>
            earlier.SpanStart <= line.SpanStart && (earlier.Parent is BlockSyntax or SwitchSectionSyntax ? line.Ancestors().Contains(earlier.Parent) : line == earlier);

        // A line of a scene being made, written: its Spawn's, or nothing yet. Any other line is as it always is, once what it needs is
        // there before it: the Spawn of a node it uses, and what the lines above it said of the others.
        bool GodotSpawnLine(StatementSyntax line, int depth)
        {
            if (!IsGodotHost || code == null) return false;
            if (line is LocalDeclarationStatementSyntax decl && decl.Declaration.Variables.Count == 1 && IsGodotInstantiateDecl(decl, model)
                && model.GetDeclaredSymbol(decl.Declaration.Variables[0]) is ILocalSymbol local)
            {
                var instantiated = GodotInstantiated(decl.Declaration.Variables[0].Initializer.Value, out var spawned);
                if (!IsIdentity(spawned)) return false;
                GodotSettle(line, null, depth);
                godotMaking[decl] = GodotBegin(decl, local, instantiated, spawned);
                return true;
            }
            if (GodotAddsNew(line, out var whole, out var one) is InvocationExpressionSyntax made)
            {
                GodotSettle(line, null, depth);
                var making = GodotBegin(null, null, made, one);
                if (!making.Refused) GodotMake(making, line, GodotAddedUnder(whole, (IMethodSymbol)model.GetSymbolInfo(whole).Symbol, one), false, depth);
                return true;
            }
            foreach (var making in godotMaking.Values.Where(of => of.From.SpanStart < line.SpanStart && FollowsIn(line, of.From)).ToList())
            {
                var lines = making.Lines;
                if (making.Taken.Contains(line) || lines.Freed.Contains(line))
                    return true;
                if (lines.With.Contains(line))
                {
                    if (making.Refused) return true;
                    GodotSettle(line, making, depth);
                    GodotSay(making, line, false);
                    return true;
                }
                if (lines.Before.Contains(line) && !making.Refused && !making.There.Contains(line))
                {
                    GodotSettle(line, making, depth);
                    if (lines.Left == line)
                        GodotSayLeft(line, making.Local);
                    GodotMake(making, line, null, true, depth);
                }
                if (!lines.Adds.TryGetValue(line, out var with))
                    continue;
                if (making.Refused)
                {
                    making.Taken.UnionWith(with);
                    return true;
                }
                GodotSettle(line, making, depth);
                var call = (InvocationExpressionSyntax)((ExpressionStatementSyntax)line).Expression;
                string parent = GodotAddedUnder(call, (IMethodSymbol)model.GetSymbolInfo(call).Symbol, making.Type);
                if (making.There.Any(there => FollowsIn(line, there)))
                {
                    if (parent != null)
                    {
                        godotAddsUnder = true;
                        Line(depth, $"{making.Local.Name}.Add(GodotUnder {{ node = {parent} }});");
                        Line(depth, $"{making.Local.Name}.SetParent({parent}, false);");
                    }
                    return true;
                }
                foreach (var said in with)
                {
                    if (said is LocalDeclarationStatementSyntax)
                    {
                        Statement(said, depth);
                        making.Taken.Add(said);
                    }
                    else
                    {
                        making.Taken.Add(said);
                        GodotSay(making, said, true);
                    }
                }
                GodotMake(making, line, parent, lines.Kept.Contains(line), depth);
                return true;
            }
            GodotSettle(line, null, depth);
            return false;
        }

        // A line that needs a node in the match which isn't sure to be added
        void GodotSayLeft(StatementSyntax line, ILocalSymbol local)
        {
            string node = local.Name;
            if (line is ForStatementSyntax or WhileStatementSyntax or DoStatementSyntax or CommonForEachStatementSyntax && GodotAddsIn(line, local, model))
                RefuseAt(line, "PGC0003", $"`{node}` is one node, and this loop adds it each time it runs. Move `var {node} = ...Instantiate<{local.Type.Name}>();` into the loop, for a node each time.");
            else
                RefuseAt(line, "PGC0003", $"`{Short(line is ExpressionStatementSyntax said ? said.Expression : (SyntaxNode)line)}` needs `{node}` in the match, and not every way on from there adds it to the scene. Move this line below the one that adds `{node}`, or have each way call `AddChild({node})` or `{node}.QueueFree()`, with no return or wait before that.");
        }

        // `AddChild(Scene.Instantiate<T>());`: what instantiates it. null for any other line
        InvocationExpressionSyntax GodotAddsNew(StatementSyntax line, out InvocationExpressionSyntax call, out INamedTypeSymbol type)
        {
            type = null;
            call = (line as ExpressionStatementSyntax)?.Expression as InvocationExpressionSyntax;
            return call != null && call.ArgumentList.Arguments.Count > 0 && model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "AddChild" or "AddSibling" } adds && IsGodot(adds.ContainingType)
                && GodotInstantiated(call.ArgumentList.Arguments[0].Expression, out type) is InvocationExpressionSyntax made && IsIdentity(type) ? made : null;
        }

        // Whether a line is written by GodotSpawnLine, or has lines before it from there
        bool IsGodotSpawnLine(StatementSyntax line) =>
            IsGodotHost && code != null && (GodotAddsNew(line, out _, out _) != null || godotMaking.Values.Any(making => making.Lines.With.Contains(line) || making.Lines.Before.Contains(line)
                || making.Lines.Freed.Contains(line) || making.Lines.Adds.ContainsKey(line)));

        // What the lines so far gave the nodes that are being made, worked out before `line`, which may change what they read:
        // `node.Number = Next; Next++; AddChild(node);`. `but`: the one the line is of
        void GodotSettle(StatementSyntax line, GodotMaking but, int depth)
        {
            foreach (var making in godotMaking.Values)
            {
                if (making == but || making.Refused || making.From.SpanStart >= line.SpanStart || !FollowsIn(line, making.From) || making.There.Any(there => FollowsIn(line, there)))
                    continue;
                foreach (var said in making.Said.Where(said => !said.Steady && FollowsIn(line, said.At)))
                {
                    string name = FreshName(making.From, making.Local.Name + char.ToUpperInvariant(said.Name[0]) + said.Name.Substring(1));
                    Line(depth, TypeName(said.Type, said.At) + " " + name + " = " + said.Text + ";");
                    said.Text = name;
                    said.Steady = true;
                }
            }
        }

        // `Scene.Instantiate<T>()`, or `Scene.Instantiate() as T`
        InvocationExpressionSyntax GodotInstantiated(ExpressionSyntax value, out INamedTypeSymbol type)
        {
            type = null;
            var init = Strip(value);
            bool instantiates(ExpressionSyntax e) => e is InvocationExpressionSyntax && model.GetSymbolInfo(e).Symbol is IMethodSymbol { Name: "Instantiate" } method && IsGodotPackedScene(method.ContainingType);
            if (instantiates(init))
            {
                type = (((IMethodSymbol)model.GetSymbolInfo(init).Symbol).TypeArguments is { Length: 1 } given ? given[0] : model.GetTypeInfo(init).Type) as INamedTypeSymbol;
                return (InvocationExpressionSyntax)init;
            }
            if (init is BinaryExpressionSyntax cast && cast.IsKind(SyntaxKind.AsExpression) && instantiates(Strip(cast.Left)))
            {
                type = model.GetTypeInfo(cast).Type as INamedTypeSymbol;
                return (InvocationExpressionSyntax)Strip(cast.Left);
            }
            return null;
        }

        GodotMaking GodotBegin(LocalDeclarationStatementSyntax decl, ILocalSymbol local, InvocationExpressionSyntax instantiated, INamedTypeSymbol spawned)
        {
            var scene = ReceiverOf(instantiated);
            var making = new GodotMaking { From = decl, Local = local, Type = spawned, Scene = scene };
            if (decl != null)
            {
                var lines = decl.Parent is BlockSyntax or SwitchSectionSyntax ? StatementsIn(decl.Parent) : default;
                making.Lines = GodotSpawnLines(lines, lines.IndexOf(decl), local, model);
                GodotMadeUses(lines.Skip(lines.IndexOf(decl) + 1), local);
            }
            // The bake resolves exported names, not an expression selecting a node at run time.
            if (Strip(scene) is ConditionalExpressionSyntax)
            {
                RefuseAt(scene, "PGC0003", GodotSpawnAdvice);
                making.Refused = true;
            }
            else if (Strip(scene) is MemberAccessExpressionSyntax access && !(Strip(access.Expression) is ThisExpressionSyntax)
                && model.GetSymbolInfo(access).Symbol is { IsStatic: false })
            {
                RefuseAt(access, "PGC0003", $"`{access}` reads a PackedScene through another node. Put `[Export] public PackedScene {access.Name};` on the spawning node, assign the .tscn in the Inspector and call `{access.Name}.Instantiate<{spawned.Name}>()` here.");
                making.Refused = true;
            }
            else if (decl != null && making.Lines.Adds.Count == 0 && making.Lines.Before.Count == 0 && making.Lines.Freed.Count == 0)
            {
                RefuseAt(instantiated, "PGC0003", $"`{local.Name}` is never added to the scene. Call `AddChild({local.Name});` or `AddSibling({local.Name});`.");
                making.Refused = true;
            }
            else
                making.Id = GodotSceneIndex(scene?.ToString() ?? spawned.Name);
            return making;
        }

        // One line that says what a node is made with. `added`: it's in the scene by then
        void GodotSay(GodotMaking making, StatementSyntax line, bool added)
        {
            var said = ((ExpressionStatementSyntax)line).Expression;
            void say(string name, ExpressionSyntax value, ITypeSymbol type, Func<string, string> with = null, INamedTypeSymbol of = null) =>
                making.Said.Add(new GodotMadeWith { At = line, Of = of, Name = name, Text = Expression(value), Type = type, As = with, Steady = IsSteady(value) });
            if (said is AssignmentExpressionSyntax set)
            {
                var member = (MemberAccessExpressionSyntax)Strip(set.Left);
                var type = model.GetTypeInfo(set.Left).Type;
                var symbol = model.GetSymbolInfo(member).Symbol;
                bool flat = IsGodotFlat(making.Type), body = IsGodot2DBody(making.Type);
                switch (member.Name.Identifier.ValueText)
                {
                    case "Position":
                        say("position", set.Right, type);
                        return;
                    case "GlobalPosition":
                        say(added ? "place" : "position", set.Right, type);
                        return;
                    case "Quaternion":
                        say("rotation", set.Right, type);
                        return;
                    case "Rotation" or "GlobalRotation" when symbol is IPropertySymbol && IsGodot(symbol.ContainingType):
                        say(added && member.Name.Identifier.ValueText == "GlobalRotation" ? "turn" : "rotation", set.Right, type,
                            body ? null : flat ? (Func<string, string>)(by => "Godot.Turn(" + by + ")") : by => "quaternion.Euler(" + by + ")");
                        return;
                    case "LinearVelocity":
                        say("velocity", set.Right, type);
                        return;
                    case "Velocity" when GodotBodyKind(making.Type) is "Character3D" or "Character2D":
                        say("velocity", set.Right, type);
                        return;
                    case "AngularVelocity":
                        say("spin", set.Right, type);
                        return;
                }
                if (IsGodotProcessMode(symbol))
                {
                    say("mode", set.Right, type);
                    return;
                }
                if (IsGodot(symbol?.ContainingType))
                {
                    string name = member.Name.Identifier.ValueText;
                    RefuseAt(member, "PGC0003", $"`{name}` can't be set on a node code makes. Set it on the scene's root in the Inspector, or set one of its place, its rotation, its velocity or your own fields here.");
                    return;
                }
                say(member.Name.Identifier.ValueText, set.Right, type, null, Lineage(making.Type).FirstOrDefault(of => Same(of, symbol?.ContainingType)) ?? making.Type);
                return;
            }
            var call = (InvocationExpressionSyntax)said;
            var given = call.ArgumentList.Arguments[model.GetSymbolInfo(call).Symbol.Name == "GiveOwnership" ? 0 : 1].Expression;
            say(model.GetSymbolInfo(call).Symbol.Name == "GiveOwnership" ? "owner" : "chunk", given, model.GetTypeInfo(given).Type);
        }

        // A making's Spawn, before `line` or where it is. `under`: the entity it's added under, null for none. `named`: a later line has it
        void GodotMake(GodotMaking making, StatementSyntax line, string under, bool named, int depth)
        {
            making.There.Add(line);
            var type = making.Type;
            var at = (SyntaxNode)making.From ?? line;
            string local = making.Local?.Name ?? FreshName(line, "made");
            var said = making.Said.Where(one => FollowsIn(line, one.At) || making.Taken.Contains(one.At)).ToList();
            // (the last wins)
            string given(params string[] names) => said.LastOrDefault(one => one.Of == null && names.Contains(one.Name)) is GodotMadeWith last ? last.As?.Invoke(last.Text) ?? last.Text : null;
            bool lastIs(string name, string other) => said.LastOrDefault(one => one.Of == null && (one.Name == name || one.Name == other))?.Name == name;
            string posExpr = given("position", "place"), rotExpr = given("rotation", "turn"), speedExpr = given("velocity"), spinExpr = given("spin"),
                ownerExpr = given("owner"), chunkExpr = given("chunk"), modeExpr = given("mode");

            From(at);
            var comps = new List<string>();
            // A component as the scene's root has it, which the addon's bake knows, and over it what the code sets
            string OfScene(string component, string name, List<string> sets, string otherwise = "", string whole = null)
            {
                string inScene = GodotSceneValues(making.Id, whole ?? component, otherwise) + "()";
                if (sets.Count == 0) return inScene;
                name = FreshName(at, local + name);
                Line(depth, "mut " + component + " " + name + " = " + inScene + ";");
                foreach (string set in sets)
                    Line(depth, name + "." + set + ";");
                return name;
            }
            foreach (var c in Lineage(type).Reverse())
            {
                string compName = ComponentName(c);
                var fields = said.Where(one => Same(one.Of, c)).GroupBy(one => one.Name).Select(of => of.Last()).OrderBy(one => said.IndexOf(one)).Select(one => one.Name + " = " + one.Text).ToList();
                comps.Add(c.GetMembers().Any(m => m is IFieldSymbol or IPropertySymbol && m.GetAttributes().Any(a => a.AttributeClass?.Name == "ExportAttribute") && FieldKind(m) == "state")
                    ? OfScene(compName, compName.Replace(".", "_"), fields, whole: Qualified(c))
                    : fields.Count == 0 ? compName : compName + " { " + string.Join(", ", fields) + " }");
            }
            // The scene supplies each omitted member independently, even when code explicitly sets the other to zero.
            bool flat = IsGodotFlat(type);
            bool is2D = flat || IsGodot2DBody(type);
            posExpr ??= GodotScenePose(making.Id, "position", is2D ? "float2" : "float3");
            if (rotExpr == null)
            {
                rotExpr = GodotScenePose(making.Id, "rotation", is2D ? "float" : "quaternion");
                if (flat) rotExpr = "Godot.Turn(" + rotExpr + ")";
            }
            string kind = GodotBodyKind(type);
            if (kind != "")
            {
                string box = is2D ? "Box2D" : "Box3D";
                var sets = new List<string> { "position = " + posExpr, (is2D ? "angle = " : "rotation = ") + rotExpr };
                bool walks = kind.StartsWith("Character", StringComparison.Ordinal);
                if (speedExpr != null && !walks) sets.Add("velocity = " + speedExpr);
                if (spinExpr != null) sets.Add((is2D ? "spin = " : "angularVelocity = ") + spinExpr);
                comps.Add(OfScene(box + ".Body", "Body", sets, kind.StartsWith("Static", StringComparison.Ordinal) ? "type = " + box + ".BodyType.Static" : ""));
                if (IsGodotCar(type)) comps.Add("Vehicles.Vehicle");
                if (walks)
                    comps.Add(OfScene("Godot." + kind, "Character", speedExpr == null ? new List<string>() : new List<string> { "velocity = " + speedExpr }));
            }
            else
            {
                if (flat) posExpr = "Godot.Place(" + posExpr + ")";
                if (under != null && lastIs("place", "position"))
                    posExpr = GodotPlaceUnder() + "(" + TheWorld(at) + ", " + under + ", " + posExpr + ")";
                if (under != null && lastIs("turn", "rotation"))
                    rotExpr = (flat ? GodotTurnUnder2D() : GodotTurnUnder()) + "(" + TheWorld(at) + ", " + under + ", " + rotExpr + ")";
                comps.Add($"Transform {{ localPosition = {posExpr}, localRotation = {rotExpr} }}");
            }
            comps.Add($"GodotScene {{ scene = {making.Id} }}");
            if (under != null)
            {
                godotAddsUnder = true;
                comps.Add($"GodotUnder {{ node = {under} }}");
            }
            if (modeExpr != null)
                comps.Add($"Godot.ProcessMode {{ process_mode = {modeExpr} }}");
            if (ownerExpr != null)
                comps.Add($"Owner {{ player = {ownerExpr} }}");
            if (chunkExpr != null)
                comps.Add($"Visibility {{ group = {chunkExpr}.group }}");

            // What the scene's root has besides, which only the addon knows, goes on this line too: the shapes, layers and mode the
            // Inspector gave it, and where the root is of a class that extends this one, that class
            // (godot/addons/purr/build/purr_build_csharp.gd, with_scene_values)
            string spawnCall = $"Spawn({string.Join(", ", comps)}); // @spawn {making.Id} {Qualified(type)}";
            Line(depth, named || under != null ? $"Entity<{ComponentName(type)}> {local} = {spawnCall}" : spawnCall);
            if (making.Local != null)
                made.Add(making.Local);
            if (under != null)
                Line(depth, $"{local}.SetParent({under}, false);");
        }

        // A place and a turn in the world as what is put under another node has them, for `GlobalPosition` and `GlobalRotation`
        // set once it's added. Before that they are its own, as Godot's are out of the tree
        string GodotPlaceUnder() => Use("GodotPlaceUnder",
            "// A place in the world as a node put under another has it\n" +
            "float3 GodotPlaceUnder(World world, Entity above, float3 at)\n" +
            "{\n" +
            "    return world.Has<Transform>(above) ? Math.Transform(Math.Inverse(world.LocalToWorld(above)), at) : at;\n" +
            "}\n");

        string GodotTurnUnder() => Use("GodotTurnUnder",
            "// A turn in the world as a node put under another has it\n" +
            "quaternion GodotTurnUnder(World world, Entity above, quaternion turn)\n" +
            "{\n" +
            "    return world.Has<Transform>(above) ? Math.Mul(Math.Inverse(" + UnityRotationOf() + "(world.LocalToWorld(above))), turn) : turn;\n" +
            "}\n");

        string GodotTurnUnder2D() => Use("GodotTurnUnder2D",
            "// A 2D node's rotation in the world as one put under another has it\n" +
            "quaternion GodotTurnUnder2D(World world, Entity above, quaternion turn)\n" +
            "{\n" +
            "    return world.Has<Transform>(above) ? Godot.TurnUnder(world.LocalToWorld(above), Godot.Angle(turn)) : turn;\n" +
            "}\n");

        string GodotScenePose(int scene, string member, string type)
        {
            string name = $"GodotScene{scene}__{member}";
            string fallback = type == "quaternion" ? "quaternion.identity" : "default";
            return Use(name, $"{type} {name}() {{ return {fallback}; }} // @scene {scene} @{member} {type}\n") + "()";
        }

        // A scene's root's component as the Inspector has it. The addon writes the line again with the values
        // (godot/addons/purr/build/purr_build_csharp.gd, with_scene_values), by the mark at its end; here, the script's own.
        // It is outside every namespace, so `component` is the full name, which the addon knows the class by too.
        // `otherwise`: what it has where the addon says nothing of the scene.
        string GodotSceneValues(int scene, string component, string otherwise = "")
        {
            string name = $"GodotScene{scene}_{component.Replace(".", "_")}", values = otherwise == "" ? "{ }" : "{ " + otherwise + " }";
            return Use(name, $"{component} {name}() {{ return {component} {values}; }} // @scene {scene} {component}\n");
        }

        // ---- Godot `is Player p` / `is RigidBody3D rb` pattern matching on Entity / Node3D / Node2D ----

        string GodotIsPattern(IsPatternExpressionSyntax pattern)
        {
            if (!IsGodotHost || code == null) return null;
            var exprType = model.GetTypeInfo(pattern.Expression).Type;
            if (exprType == null || (!IsGodotEntityNode(exprType) && !IsIdentity(exprType)))
                return null;
            bool negated = pattern.Pattern is UnaryPatternSyntax not && not.IsKind(SyntaxKind.NotPattern);
            var inner = negated ? ((UnaryPatternSyntax)pattern.Pattern).Pattern : pattern.Pattern;
            if (negated && inner is DeclarationPatternSyntax) return null;
            // In `is not Orb` Roslyn can parse Orb as a constant pattern and bind it to a type.
            var named = (inner as DeclarationPatternSyntax)?.Designation is SingleVariableDesignationSyntax single ? model.GetDeclaredSymbol(single) as ILocalSymbol : null;
            var asked = ClassOf(inner, model);
            string test = GodotNodeTypeTest(pattern, pattern.Expression, asked, named);
            return test == null ? GodotTypeUntested(pattern, pattern.Expression, asked) : negated ? "!" + test : test;
        }

        // `Touched is AnimatableBody3D lift`: the match has no word of which of Godot's nodes this was
        string GodotTypeUntested(SyntaxNode at, ExpressionSyntax value, ITypeSymbol asked)
        {
            if (asked == null || asked.TypeKind != TypeKind.Class || !(IsGodot(asked) || asked.Name.StartsWith("Simulated", StringComparison.Ordinal) && asked.DeclaringSyntaxReferences.Length == 0))
                return null;
            string based = asked.Name.StartsWith("Simulated", StringComparison.Ordinal) ? asked.Name
                : asked.Name is "AnimatableBody3D" or "AnimatableBody2D" or "StaticBody3D" or "Area3D" or "Area2D" ? "Simulated" + asked.Name : "SimulatedIdentity";
            return RefuseAt(at, "PCS0130", $"Simulated code can't ask whether a node is {(asked.Name[0] is 'A' or 'O' ? "an" : "a")} `{asked.Name}`. Give those nodes a script, like `class Lift : {based}`, and test for that: `{Short(Strip(value))} is Lift lift`.");
        }

        string GodotIsType(BinaryExpressionSyntax b)
        {
            if (!IsGodotHost || code == null || !b.IsKind(SyntaxKind.IsExpression)) return null;
            var exprType = model.GetTypeInfo(b.Left).Type;
            if (exprType == null || (!IsGodotEntityNode(exprType) && !IsIdentity(exprType)))
                return null;
            var asked = model.GetTypeInfo(b.Right).Type;
            return GodotNodeTypeTest(b, b.Left, asked) ?? GodotTypeUntested(b, b.Left, asked);
        }

        string GodotNodeTypeTest(ExpressionSyntax at, ExpressionSyntax value, ITypeSymbol targetType, ILocalSymbol named = null)
        {
            if (targetType == null) return null;
            string component = IsIdentity(targetType) ? ComponentName(targetType) : !IsGodot(targetType) ? null : targetType.Name switch
            {
                "RigidBody3D" => "Box3D.Body",
                "RigidBody2D" => "Box2D.Body",
                "VehicleBody3D" => "Vehicles.Vehicle",
                "VehicleWheel3D" => "Vehicles.VehicleWheel",
                "CollisionShape3D" or "CollisionShape2D" or "CollisionPolygon2D" when GodotShapesReached() => "Godot.CollisionShape",
                "RayCast3D" or "RayCast2D" => "Godot.RayCast",
                GodotObstacle or GodotRegion => GodotGroundComponent(targetType),
                "CharacterBody3D" => "Godot.Character3D",
                "CharacterBody2D" => "Godot.Character2D",
                _ => null,
            };
            if (component == null)
                return null;
            string entity = EntityText(value);
            var kept = named == null ? ((string, string Name)?)null : NameKept(at, value, named, IsIdentity(targetType) ? SaidToBe(value, (INamedTypeSymbol)targetType, entity) : entity);
            return KeptTest(kept, TheWorld(at) + (PreviousOf(value, code) ? ".HasPrevious<" : ".Has<") + component + ">(" + (kept?.Name ?? entity) + ")", false, at);
        }

        // `ApplyCentralImpulse`, `ApplyImpulse`, `ApplyCentralForce`, `ApplyForce`, `ApplyTorque` or `ApplyTorqueImpulse`, of
        // the entity's own body or another's. Always one line: under an `if` with no braces a second would run whatever it
        // says. What needs more is a helper's, which also works each argument out once, before another's body is edited.
        string GodotPush(InvocationExpressionSyntax call, ExpressionSyntax receiver, IMethodSymbol method, bool self)
        {
            // By the parameter each is for: `ApplyImpulse(position: at, impulse: j)`
            string Given(int parameter) => call.ArgumentList.Arguments
                .Where((a, i) => (a.NameColon == null ? i : method.Parameters.ToList().FindIndex(p => p.Name == a.NameColon.Name.Identifier.ValueText)) == parameter)
                .Select(a => Expression(a.Expression)).FirstOrDefault();
            bool is2d = method.ContainingType.Name.EndsWith("2D", StringComparison.Ordinal);
            bool turns = method.Name.StartsWith("ApplyTorque", StringComparison.Ordinal);
            string push = Given(0), at = turns ? null : Given(1);
            if (method.Name is "ApplyCentralForce" or "ApplyForce" or "ApplyTorque") // A tick's worth of it, at once
                push = "(" + push + ") * " + (code?.TimeName ?? "time") + ".dt";
            if (self)
                return at != null ? GodotPushAt(is2d) + "(body, " + push + ", " + at + ")"
                    : "body." + (!turns ? "impulse" : is2d ? "turn" : "angularImpulse") + " += " + push;
            if (ParallelEditRefused(call, is2d ? "Box2D.Body" : "Box3D.Body"))
                return "";
            string helper = at != null ? GodotPushOtherAt(is2d) : turns ? GodotTurnOther(is2d) : GodotPushOther(is2d);
            return helper + "(" + TheWorld(call) + ", " + EntityText(receiver) + ", " + push + (at != null ? ", " + at : "") + ")";
        }

        string GodotPushAt(bool is2d) => is2d
            ? Use("GodotPushAt2D",
                "// Godot's ApplyImpulse (ApplyForce: a tick's worth) beside the body's middle: the push, and the turn it makes\n" +
                "void GodotPushAt2D(mut Box2D.Body body, float2 push, float2 at)\n" +
                "{\n" +
                "    body.impulse += push;\n" +
                "    body.turn += at.x * push.y - at.y * push.x;\n" +
                "}\n")
            : Use("GodotPushAt3D",
                "// Godot's ApplyImpulse (ApplyForce: a tick's worth) beside the body's middle: the push, and the turn it makes\n" +
                "void GodotPushAt3D(mut Box3D.Body body, float3 push, float3 at)\n" +
                "{\n" +
                "    body.impulse += push;\n" +
                "    body.angularImpulse += Math.Cross(at, push);\n" +
                "}\n");

        string GodotPushOtherAt(bool is2d)
        {
            GodotPushAt(is2d);
            string d = is2d ? "2" : "3";
            return Use("GodotPushOtherAt" + d + "D",
                $"// ...of another entity's body\nvoid GodotPushOtherAt{d}D(mut World world, Entity other, float{d} push, float{d} at)\n" +
                $"{{\n    world.Edit<Box{d}D.Body>(other, body) {{ GodotPushAt{d}D(body, push, at); }}\n}}\n");
        }

        string GodotPushOther(bool is2d)
        {
            string d = is2d ? "2" : "3";
            return Use("GodotPushOther" + d + "D",
                $"// Godot's ApplyCentralImpulse (ApplyCentralForce: a tick's worth) of another entity's body\n" +
                $"void GodotPushOther{d}D(mut World world, Entity other, float{d} push)\n" +
                $"{{\n    world.Edit<Box{d}D.Body>(other, body) {{ body.impulse += push; }}\n}}\n");
        }

        string GodotTurnOther(bool is2d)
        {
            string d = is2d ? "2" : "3";
            return Use("GodotTurnOther" + d + "D",
                $"// Godot's ApplyTorqueImpulse (ApplyTorque: a tick's worth) of another entity's body\n" +
                $"void GodotTurnOther{d}D(mut World world, Entity other, {(is2d ? "float" : "float3")} push)\n" +
                $"{{\n    world.Edit<Box{d}D.Body>(other, body) {{ body.{(is2d ? "turn" : "angularImpulse")} += push; }}\n}}\n");
        }

        // A statement GodotWritten writes its own way, in an Edit or as several lines: another node's place,
        // turn or velocity set, a layer or a mask set, and a query's setting or its count (Lowerer.Godot.Queries.cs). Alone
        // after an `if` or a `foreach`, it is a block there.
        bool GodotWrites(StatementSyntax statement)
        {
            if (!IsGodotHost || code == null || !(statement is ExpressionStatementSyntax es))
                return false;
            if (es.Expression is InvocationExpressionSyntax call)
                return model.GetSymbolInfo(call).Symbol is IMethodSymbol m && IsGodot(m.ContainingType)
                    && m.Name is "SetCollisionLayerValue" or "SetCollisionMaskValue";
            if (!(es.Expression is AssignmentExpressionSyntax set))
                return false;
            if (GodotSetsQuery(set) || GodotOverlapCounted(set.Right) != null)
                return true;
            var written = model.GetSymbolInfo(Strip(set.Left)).Symbol;
            if (written is IFieldSymbol { Name: "Rewind" } && IsGodotNodeBase(written.ContainingType))
                return Strip(set.Left) is MemberAccessExpressionSyntax body && !SelfEntity(body.Expression, code);
            if (!(written is IPropertySymbol p) || !IsGodot(p.ContainingType))
                return false;
            return p.Name is "CollisionLayer" or "CollisionMask" || IsGodotProcessMode(p) || IsGodotRay(p.ContainingType) || IsGodotGround(p.ContainingType)
                || p.Name is "Position" or "GlobalPosition" or "Quaternion" or "Rotation" or "LinearVelocity" or "AngularVelocity" or "Velocity"
                && Strip(set.Left) is MemberAccessExpressionSyntax other && !SelfEntity(other.Expression, code) && !IsGodotWheel(model.GetTypeInfo(other.Expression).Type) && !IsGodotShape(model.GetTypeInfo(other.Expression).Type);
        }

        // `layers.layer` or `layers.mask`, or another body's: set, and its filter with it (packages/godot/filters.purr).
        // `value` is all of it, with the one there is in `was`
        void GodotLayerWrite(SyntaxNode at, int depth, ExpressionSyntax receiver, bool isLayer, Func<string, string> value)
        {
            string field = isLayer ? "layer" : "mask";
            if (SelfEntity(receiver, code))
            {
                string kind = GodotBodyKind(code.Identity);
                Line(depth, $"layers.{field} = {value("layers." + field)};");
                // A body physics doesn't move has no mask in its filter: Godot's holds nothing up
                string asked = kind is "Kinematic2D" or "Kinematic3D" or "Character2D" or "Character3D" or "Static2D" or "Static3D" ? "0" : "layers.mask";
                Line(depth, $"Godot.SetFilter(filter, layers.layer, {asked}, {(kind is "Area2D" or "Area3D" ? "true" : "false")});");
                if (!isLayer && kind is "Character2D" or "Character3D") Line(depth, "character.meets = layers.mask;");
                return;
            }
            string ent = EntityText(receiver), world = TheWorld(at);
            Line(depth, $"Godot.{(isLayer ? "SetLayer" : "SetMask")}({world}, {ent}, {value($"{world}.Get<Godot.Layers>({ent}).{field}")});");
        }

        // Godot exposes uint masks. A signed 32-bit value widened to long must not set our private filter bits.
        // `(uint)layers` is how C# gives them an int, whose bits these are.
        string GodotLayerBits(ExpressionSyntax value) => $"long({Expression(GodotLayersGiven(value))}) & 0xFFFFFFFFL";

        // ...and in the int that NavigationLayers are
        string GodotLayerInt(ExpressionSyntax value)
        {
            value = GodotLayersGiven(value);
            return model.GetTypeInfo(value).Type?.SpecialType == SpecialType.System_Int32 || Strip(value) is LiteralExpressionSyntax ? Expression(value) : $"int({Expression(value)})";
        }

        ExpressionSyntax GodotLayersGiven(ExpressionSyntax value)
        {
            while (Strip(value) is CastExpressionSyntax cast && model.GetTypeInfo(cast.Type).Type?.SpecialType == SpecialType.System_UInt32
                && model.GetTypeInfo(cast.Expression).Type?.SpecialType is SpecialType.System_Int32 or SpecialType.System_Int64 or SpecialType.System_UInt32)
                value = cast.Expression;
            return value;
        }

        // A property whose uint is the bits of layers: a body's, an agent's, an obstacle's or a region's
        static bool IsGodotLayers(ISymbol symbol) => symbol is IPropertySymbol layers
            && (layers.Name is "CollisionLayer" or "CollisionMask" && IsGodot(layers.ContainingType) || layers.Name is "NavigationLayers" or "AvoidanceLayers" or "AvoidanceMask" && (IsAgent(layers.ContainingType) || IsGodotGround(layers.ContainingType) || IsGodotObstacleValue(layers.ContainingType)));

        // Layers, and layers kept, added, flipped or left out by their bits: the same bits as an int's
        bool IsGodotLayerBits(ExpressionSyntax value) => Strip(value) switch
        {
            BinaryExpressionSyntax { RawKind: (int)SyntaxKind.BitwiseAndExpression or (int)SyntaxKind.BitwiseOrExpression or (int)SyntaxKind.ExclusiveOrExpression } both =>
                IsGodotLayerBits(both.Left) && (IsGodotLayerBits(both.Right) || model.GetConstantValue(both.Right).HasValue) || model.GetConstantValue(both.Left).HasValue && IsGodotLayerBits(both.Right),
            PrefixUnaryExpressionSyntax { RawKind: (int)SyntaxKind.BitwiseNotExpression } not => IsGodotLayerBits(not.Operand),
            var one => IsGodotLayers(model.GetSymbolInfo(one).Symbol),
        };

        // `(int)(CollisionLayer >> 1)`: the simulation has no uint, whose sum or shift isn't an int's
        string GodotLayerCast(CastExpressionSyntax cast, ITypeSymbol from)
        {
            if (!IsGodotHost || from?.SpecialType != SpecialType.System_UInt32)
                return null;
            var layers = cast.Expression.DescendantNodesAndSelf().OfType<ExpressionSyntax>().FirstOrDefault(e => e is not ParenthesizedExpressionSyntax && IsGodotLayers(model.GetSymbolInfo(e).Symbol));
            if (layers == null)
                return null;
            string name = model.GetSymbolInfo(layers).Symbol.Name.Replace("Layers", "Layer"), on = layers is MemberAccessExpressionSyntax of ? of.Expression + "." : "";
            Report(cast, "PCS0300", $"`{layers}` is a `uint`, which can't be cast in simulated code. Use it as it is, `({layers} & 2) != 0`, or ask for one layer: `{on}Get{name}Value(2)`.");
            return "0";
        }

        // A query's. One that may leave layer 1 out needs every body's layer written (PurrLowerLayers.resolve)
        string GodotQueryMask(ExpressionSyntax value)
        {
            if (!(model.GetConstantValue(value) is { HasValue: true, Value: { } bits }) || (Convert.ToInt64(bits, CultureInfo.InvariantCulture) & 1) == 0) godotQueriesPick = true;
            return GodotLayerBits(value);
        }

        // A line that writes to Godot's node its own way, in an Edit or as several lines: a statement, or a method's arrow
        // body (`void Stop() => Other.LinearVelocity = Vector3.Zero;`). False for any other
        bool GodotWritten(ExpressionSyntax e, SyntaxNode at, int depth)
        {
            if (!IsGodotHost || code == null) return false;

            // Runtime collision layer/mask statements: `CollisionLayer = ...;`, `other.CollisionMask = ...;`, `SetCollisionLayerValue(n, bool);`, `other.SetCollisionMaskValue(n, bool);`
            if (e is InvocationExpressionSyntax layerCall
                && model.GetSymbolInfo(layerCall).Symbol is IMethodSymbol lm && IsGodot(lm.ContainingType)
                && lm.Name is "SetCollisionLayerValue" or "SetCollisionMaskValue" && !IsGodotRay(lm.ContainingType) && layerCall.ArgumentList.Arguments.Count == 2)
            {
                var args = layerCall.ArgumentList.Arguments;
                var layerConst = model.GetConstantValue(args[0].Expression);
                var valConst = model.GetConstantValue(args[1].Expression);
                if (layerConst.HasValue && layerConst.Value is int layerNum && layerNum >= 1 && layerNum <= 32
                    && valConst.HasValue && valConst.Value is bool on)
                {
                    bool isLayer = lm.Name == "SetCollisionLayerValue";
                    string bit = "0x" + (1L << (layerNum - 1)).ToString("X", CultureInfo.InvariantCulture) + "L";
                    From(at);
                    GodotLayerWrite(layerCall, depth, ReceiverOf(layerCall), isLayer, was => on ? $"{was} | {bit}" : $"{was} & ~{bit}");
                    return true;
                }
            }

            if (!(e is AssignmentExpressionSyntax assign)) return false;
            if (GodotProcessWritten(assign, at, depth) || GodotRayWritten(assign, at, depth) || GodotGroundWritten(assign, at, depth)) return true;
            // `CollisionLayer = expr;` / `this.CollisionLayer = expr;` / `other.CollisionLayer = expr;` (and `CollisionMask`)
            var assignLeftSym = model.GetSymbolInfo(Strip(assign.Left)).Symbol;
            // Another body's `Rewind`
            if (assignLeftSym != null && IsGodotNodeBase(assignLeftSym.ContainingType) && assignLeftSym.Name == "Rewind"
                && Strip(assign.Left) is MemberAccessExpressionSyntax past && !SelfEntity(past.Expression, code))
            {
                string body = HasBody2D(model.GetTypeInfo(past.Expression).Type) ? "Box2D.Body" : "Box3D.Body";
                if (ParallelEditRefused(assign, body))
                    return true;
                string of = EntityText(past.Expression), edit = Fresh("purrEd"), rewinds = GodotEditValue(assign.Right, body, of, edit);
                From(at);
                Line(depth, $"{TheWorld(assign)}.Edit<{body}>({of}, {edit}) {{ {edit}.rewind {assign.OperatorToken.Text} {rewinds}; }}");
                return true;
            }
            // Another entity's Godot transform/body property assignment (`other.Position = ...;`, `other.Quaternion = ...;`)
            if (assignLeftSym != null && IsGodot(assignLeftSym.ContainingType)
                && assignLeftSym.Name is "Position" or "GlobalPosition" or "Quaternion" or "Rotation" or "GlobalRotation" or "LinearVelocity" or "AngularVelocity" or "Velocity"
                && Strip(assign.Left) is MemberAccessExpressionSyntax otherMa
                && !SelfEntity(otherMa.Expression, code) && !IsGodotWheel(model.GetTypeInfo(otherMa.Expression).Type) && !IsGodotShape(model.GetTypeInfo(otherMa.Expression).Type))
            {
                var rtype = model.GetTypeInfo(Strip(otherMa.Expression)).Type;
                if (IsIdentity(rtype) || IsGodotEntityNode(rtype))
                {
                    bool b3 = HasBody3D(rtype), b2 = HasBody2D(rtype);
                    string comp = null, field = null;
                    // Its angles, in the world too: a body's are the one rotation it has; any other node's are worked out
                    // under what is above it, so they are set whole
                    bool angles = assignLeftSym.Name is "Rotation" or "GlobalRotation" && !b2, under = assignLeftSym.Name == "GlobalRotation" && !b3 && !b2;
                    switch (assignLeftSym.Name)
                    {
                        case "Position":
                        case "GlobalPosition":
                            comp = b3 ? "Box3D.Body" : b2 ? "Box2D.Body" : "Transform";
                            field = (b3 || b2 || assignLeftSym.Name == "GlobalPosition") ? "position" : "localPosition";
                            break;
                        case "Rotation":
                        case "GlobalRotation":
                            // A number in 2D; in 3D Godot's angles, which make its rotation whole
                            if (b2) { comp = "Box2D.Body"; field = "angle"; }
                            else if (under && !assign.IsKind(SyntaxKind.SimpleAssignmentExpression) || !assign.IsKind(SyntaxKind.SimpleAssignmentExpression) && !assign.IsKind(SyntaxKind.AddAssignmentExpression) && !assign.IsKind(SyntaxKind.SubtractAssignmentExpression))
                            {
                                From(at);
                                Line(depth, RefuseAt(assign, "PCS0515", $"Set all of `{assign.Left}` at once: `{assign.Left} = ...;`. Calculate the new angle first.") + ";");
                                return true;
                            }
                            else { comp = b3 ? "Box3D.Body" : "Transform"; field = b3 ? "rotation" : "localRotation"; }
                            break;
                        case "Quaternion":
                            comp = b3 ? "Box3D.Body" : "Transform";
                            field = b3 ? "rotation" : "localRotation";
                            break;
                        case "LinearVelocity":
                            if (b3 || b2) { comp = b3 ? "Box3D.Body" : "Box2D.Body"; field = "velocity"; }
                            break;
                        case "AngularVelocity":
                            if (b3 || b2) { comp = b3 ? "Box3D.Body" : "Box2D.Body"; field = b3 ? "angularVelocity" : "spin"; }
                            break;
                        case "Velocity":
                            comp = GodotCharacterOf(rtype);
                            field = "velocity";
                            break;
                    }
                    if (comp != null && field != null)
                    {
                        if (ParallelEditRefused(assign, comp))
                            return true;
                        string ent = EntityText(otherMa.Expression);
                        string ev = Fresh("purrEd");
                        string rhs = GodotEditValue(assign.Right, comp, ent, ev);
                        string op = assign.OperatorToken.Text;
                        if (angles && op != "=") // The angles it has, with these on them
                        {
                            rhs = (b3 ? "Godot.Euler(" + ev + ".rotation)" : GodotEditValue(assign.Left, comp, ent, ev)) + " " + op.TrimEnd('=') + " (" + rhs + ")";
                            op = "=";
                        }
                        if (under)
                        {
                            string above = TheWorld(assign) + ".ParentToWorld(" + ent + ")";
                            rhs = IsGodotFlat(rtype) ? "Godot.TurnUnder(" + above + ", " + rhs + ")" : "Math.Mul(Math.Inverse(" + UnityRotationOf() + "(" + above + ")), quaternion.Euler(" + rhs + "))";
                        }
                        else if (angles)
                            rhs = (IsGodotFlat(rtype) ? "Godot.Turn" : "quaternion.Euler") + "(" + rhs + ")";
                        if (comp == "Transform" && field is "position" or "localPosition" && IsGodotFlat(rtype))
                        {
                            if (op != "=")
                                rhs = $"{ev}.{field}.xy {op.TrimEnd('=')} ({rhs})";
                            rhs = $"Godot.Place({rhs})";
                            op = "=";
                        }
                        From(at);
                        Line(depth, $"{TheWorld(assign)}.Edit<{comp}>({ent}, {ev}) {{ {ev}.{field} {op} {rhs}; }}");
                        return true;
                    }
                }
            }
            if (assignLeftSym != null && IsGodot(assignLeftSym.ContainingType)
                && assignLeftSym.Name is "CollisionLayer" or "CollisionMask"
                && assignLeftSym.ContainingType.Name is not ("PhysicsRayQueryParameters3D" or "PhysicsRayQueryParameters2D"
                    or "PhysicsShapeQueryParameters3D" or "PhysicsShapeQueryParameters2D"))
            {
                var receiver = Strip(assign.Left) is MemberAccessExpressionSyntax lma ? lma.Expression : null;
                bool isLayer = assignLeftSym.Name == "CollisionLayer";
                string rhs = GodotLayerBits(assign.Right), op = assign.OperatorToken.Text.TrimEnd('=');
                From(at);
                if (!(op is "" or "|" or "&" or "^"))
                {
                    Line(depth, RefuseAt(assign, "PCS0515", $"Set `{assign.Left}` with `=`, `|=`, `&=` or `^=`: it's a set of layers, one a bit.") + ";");
                    return true;
                }
                GodotLayerWrite(assign, depth, receiver, isLayer, was => op == "" ? rhs : $"{was} {op} ({rhs})");
                return true;
            }
            return false;
        }
    }
}
