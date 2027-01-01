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

        // `var node = Scene.Instantiate<T>();` of a local that is this one node all through: one given another later is a name like any other
        bool IsGodotInstantiateDecl(LocalDeclarationStatementSyntax decl, CachedModel m) =>
            decl.Declaration.Variables.Count == 1 && GodotInstantiates(decl.Declaration.Variables[0].Initializer?.Value, m, out _) && !GodotGivenAgain(m.GetDeclaredSymbol(decl.Declaration.Variables[0]), m);

        static bool ReferencesLocal(SyntaxNode node, ISymbol local, CachedModel m)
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
        ExpressionSyntax GodotSpawnPart(StatementSyntax line, ISymbol local, CachedModel m, out bool attaches)
        {
            attaches = false;
            bool names(ExpressionSyntax e) => e != null && Same(m.GetSymbolInfo(Strip(e)).Symbol, local);
            var said = (line as ExpressionStatementSyntax)?.Expression;
            if (GodotAddsCall(said) is InvocationExpressionSyntax sure && GodotSure(sure, m)) // (`GetParent()?.AddChild(node);`)
                said = sure;
            if (said is AssignmentExpressionSyntax assign && assign.IsKind(SyntaxKind.SimpleAssignmentExpression)
                && Strip(assign.Left) is MemberAccessExpressionSyntax set && names(set.Expression))
                return IsGodotChanged(m.GetSymbolInfo(set).Symbol) || ReferencesLocal(assign.Right, local, m) || assign.Right.DescendantNodesAndSelf().OfType<AssignmentExpressionSyntax>().Any() ? null : assign.Left;
            if (!(said is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            var arguments = call.ArgumentList.Arguments;
            if (method.Name == "GiveOwnership" && arguments.Count == 1 && names(ReceiverOf(call)) && !ReferencesLocal(arguments[0], local, m)
                || method.Name == "Attach" && IsChunksType(method.ContainingType) && arguments.Count == 2 && names(ArgumentFor(call, method, 0)) && !ReferencesLocal(ArgumentFor(call, method, 1), local, m))
                return call;
            attaches = GodotAddedNode(call, method) is ExpressionSyntax node && names(node);
            return attaches ? call : null;
        }

        // The node that `AddChild(node)` or `AddSibling(node)` adds, whatever the order its arguments are in. null for another call
        static ExpressionSyntax GodotAddedNode(InvocationExpressionSyntax call, IMethodSymbol method) =>
            GodotAddsBy(call, method) == null ? null : method.Name == "CallDeferred" ? call.ArgumentList.Arguments[1].Expression : ArgumentFor(call, method, 0);

        // The call a line is, or that it makes where what's before its `?.` is there: `other?.AddChild(node);`
        static InvocationExpressionSyntax GodotAddsCall(ExpressionSyntax line) => GodotLater(line) ?? (line is ConditionalAccessExpressionSyntax maybe ? LastAsked(maybe).WhenNotNull : line) as InvocationExpressionSyntax;

        // ...whether it always does: `GetParent()?.`, as every node of the match has a parent in Godot, and `GetTree().CurrentScene?.`
        bool GodotSure(InvocationExpressionSyntax call, CachedModel m) => !(call.Expression is MemberBindingExpressionSyntax asked) || call.Parent is ConditionalAccessExpressionSyntax { Parent: not ConditionalAccessExpressionSyntax }
            && (Uncast(AskedOf(asked)) is InvocationExpressionSyntax parent && (ReceiverOf(parent) == null || ReceiverOf(parent) is ThisExpressionSyntax) && IsGodotGetParent(parent, m) || GodotTreeOf(AskedOf(asked), m, out _) != GodotTree.None);

        static bool IsGodotGetParent(ExpressionSyntax e, CachedModel m) =>
            Uncast(e) is InvocationExpressionSyntax call && CalledName(call) == "GetParent" && m.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "GetParent" } method && IsGodotHierarchyCall(method);

        ExpressionSyntax GodotAddedNode(InvocationExpressionSyntax call) => model.GetSymbolInfo(call).Symbol is IMethodSymbol method ? GodotAddedNode(call, method) : null;

        // Whether what a value is worked out from may be another thing once a node is under its parent: a parent, a child or how
        // many there are, a search, or a method of the game's that asks for one. After `AddChild(node);` it waits for that
        bool GodotSeesTree(SyntaxNode value, CachedModel m, HashSet<ISymbol> asked = null)
        {
            foreach (var at in value.DescendantNodesAndSelf())
            {
                if (!(at is InvocationExpressionSyntax || at is SimpleNameSyntax || at is ObjectCreationExpressionSyntax))
                    continue;
                var symbol = m.GetSymbolInfo(at).Symbol;
                if (symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: 0 } } called)
                {
                    if (IsGodot(called.ContainingType) ? called.ContainingType.Name is "Node" or "SceneTree" && called.Name != "IsInGroup"
                        : ApiOf(called) == Api.FindAll || IsPurr(called.ContainingType, "World") || called.MethodKind == MethodKind.DelegateInvoke)
                        return true;
                }
                else if ((symbol is IMethodSymbol || symbol is IPropertySymbol property && !IsAutoProperty(property)) && (asked ??= new HashSet<ISymbol>(SymbolEqualityComparer.Default)).Add(symbol.OriginalDefinition)
                    && (symbol.IsAbstract || symbol.IsVirtual || symbol.IsOverride || symbol.OriginalDefinition.DeclaringSyntaxReferences.Any(r => GodotSeesTree(r.GetSyntax(), ModelOf(r.SyntaxTree), asked))))
                    return true;
            }
            return false;
        }

        // Whether a value names another node that is being made and that nothing has needed or added yet, so isn't in the match
        bool GodotNamesNew(SyntaxNode value, ISymbol made, CachedModel m)
        {
            foreach (var id in value.DescendantNodesAndSelf().OfType<IdentifierNameSyntax>())
                if (m.GetSymbolInfo(id).Symbol is ILocalSymbol other && !Same(other, made) && other.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Parent: { Parent: LocalDeclarationStatementSyntax decl } }
                    && IsGodotInstantiateDecl(decl, m) && decl.Parent != null
                    && !decl.Parent.DescendantNodes().OfType<IdentifierNameSyntax>().Any(used => used.SpanStart > decl.Span.End && used.Span.End < value.SpanStart && used.Identifier.ValueText == other.Name
                        && Same(m.GetSymbolInfo(used).Symbol, other) && used.FirstAncestorOrSelf<StatementSyntax>() is StatementSyntax line && (GodotSpawnPart(line, other, m, out bool adds) == null || adds)))
                    return true;
            return false;
        }

        // A member of a node that is changed in a line of its own, whoever's node it is, and isn't among what one is made with: a
        // property with code of its own, and an interface's, too
        static bool IsGodotChanged(ISymbol member) =>
            member is IFieldSymbol { Name: "Rewind" } && IsGodotNodeBase(member.ContainingType)
            || member is IPropertySymbol property && !IsGodot(property.ContainingType) && (property.ContainingType.TypeKind == TypeKind.Interface || !IsAutoProperty(property))
            || member is IPropertySymbol { Name: "CollisionLayer" or "CollisionMask" or "Monitoring" } && IsGodot(member.ContainingType) || IsGodotBelt(member);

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
            public ISymbol LeftBy;                                                              // ...and what of a method's has it whose own ways are why (Godot.Added)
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

        bool GodotAdds(StatementSyntax line, ISymbol local, CachedModel m) => GodotSpawnPart(line, local, m, out bool attaches) != null && attaches;

        bool GodotAddsIn(SyntaxNode node, ISymbol local, CachedModel m) => node.DescendantNodesAndSelf().OfType<ExpressionStatementSyntax>().Any(line => GodotAdds(line, local, m));

        // `node.QueueFree();` of one that isn't added
        static bool GodotFrees(StatementSyntax line, ISymbol local, CachedModel m) =>
            line is ExpressionStatementSyntax { Expression: var said } && ((said as ConditionalAccessExpressionSyntax)?.WhenNotNull ?? said) is InvocationExpressionSyntax call
            && m.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "QueueFree" or "Free" } method && IsGodot(method.ContainingType)
            && ((said as ConditionalAccessExpressionSyntax)?.Expression ?? ReceiverOf(call)) is ExpressionSyntax of && Same(m.GetSymbolInfo(Strip(of)).Symbol, local);

        GodotSpawn GodotSpawnLines(IReadOnlyList<StatementSyntax> lines, int index, ILocalSymbol local, CachedModel m)
        {
            var spawn = new GodotSpawn();
            GodotPlan(spawn, lines, index + 1, local, m);
            return spawn;
        }

        void GodotPlan(GodotSpawn spawn, IReadOnlyList<StatementSyntax> lines, int from, ILocalSymbol local, CachedModel m)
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
                        bool plain = lines[k] is LocalDeclarationStatementSyntax declared && !IsGodotInstantiateDecl(declared, m) && !used(declared);
                        var said = plain ? null : GodotSpawnPart(lines[k], local, m, out bool again) is ExpressionSyntax its && !again ? its : null;
                        // (what may see the node there, or names one that isn't there yet, is a line as any other)
                        if (!plain && said == null || GodotSeesTree(lines[k], m) || GodotNamesNew(lines[k], local, m))
                            break;
                        if (plain)
                        {
                            between.Add(lines[k]);
                            continue;
                        }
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
                // Branches that use it, with nothing that does past them: each has a Spawn of its own, or none
                if (BranchesOf(lines[j]) is List<IReadOnlyList<StatementSyntax>> branches && !lines.Skip(j + 1).Any(used)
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
                    spawn.Parts.Add(GodotAddsCall(add.Expression));
                }
                var ways = GodotWaysOf(rest, local, m);
                if (ways.Left && ways.Loops == null && ways.Maybe == null && spawn.Left == null) // (one added twice is said by GodotSaySeen)
                {
                    spawn.Left = lines[j];
                    spawn.LeftBy = ways.By;
                }
                return;
            }
        }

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
                    if (!(stmts[i] is LocalDeclarationStatementSyntax decl))
                        continue;
                    if (!IsGodotInstantiateDecl(decl, m) || !(m.GetDeclaredSymbol(decl.Declaration.Variables[0]) is ILocalSymbol local)) continue;
                    var spawn = GodotSpawnLines(stmts, i, local, m);
                    f.SetInSpawn.UnionWith(spawn.Parts);
                    f.SetInSpawn.UnionWith(spawn.Freed.Select(line => ((ExpressionStatementSyntax)line).Expression).Where(freed => freed is ConditionalAccessExpressionSyntax)); // (nothing is asked of the match)
                }
            }
            model = saved;
            foreach (var asks in f.Code.DescendantNodesAndSelf().OfType<BinaryExpressionSyntax>())
            {
                if (!asks.IsKind(SyntaxKind.IsExpression) && !asks.IsKind(SyntaxKind.AsExpression)) continue;
                var lt = m.GetTypeInfo(asks.Left).Type;
                var rt = m.GetTypeInfo(asks.Right).Type;
                if (lt != null && (IsGodotEntityNode(lt) || IsIdentity(lt)))
                {
                    if (asks.IsKind(SyntaxKind.IsExpression) || IsGodotEntityNode(rt)) f.World = Max(f.World, Access.Read); // (GodotIsType, GodotAsType)
                    GodotLearnRigid(f, rt);
                }
            }
            foreach (var pat in f.Code.DescendantNodesAndSelf().OfType<IsPatternExpressionSyntax>())
            {
                var lt = m.GetTypeInfo(pat.Expression).Type;
                if (lt != null && (IsGodotEntityNode(lt) || IsIdentity(lt)))
                {
                    f.World = Max(f.World, Access.Read);
                    GodotLearnRigid(f, ClassOf(pat.Pattern is UnaryPatternSyntax not ? not.Pattern : pat.Pattern, m));
                }
            }
        }

        // The code that asks whether a node is a RigidBody3D or a RigidBody2D (`is`, `as`), and which
        readonly List<(Facts By, string Class)> godotRigidAsked = new List<(Facts, string)>();

        void GodotLearnRigid(Facts f, ITypeSymbol asked)
        {
            if (IsGodot(asked) && asked.Name is "RigidBody3D" or "RigidBody2D")
                godotRigidAsked.Add((f, asked.Name));
        }

        bool GodotAsksRigid(string rigid) => rigid != null && godotRigidAsked.Any(asked => (asked.By.Match || asked.By.Local) && asked.Class == rigid);

        static string GodotRigidClass(ITypeSymbol type) => GodotBodyKind(type) switch { "Dynamic3D" => "RigidBody3D", "Dynamic2D" => "RigidBody2D", _ => null };

        // What a rigid body has where the simulation asks for one: a CharacterBody3D and an AnimatableBody3D have a Box3D.Body
        // too. The bake gives it to the scenes' bodies (purr_build_csharp.gd, _rigid)
        string GodotRigid(string rigid) => Use("Godot." + rigid,
            "// Which nodes are a " + rigid + ", frozen ones too\n" +
            "namespace Godot\n" +
            "{\n" +
            "    component " + rigid + " { }\n" +
            "}\n");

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
                    Asks(f, Access.None);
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
            if (IsGodotMonitoring(symbol))
            {
                GodotLearnMonitoring(f, self, IsWritten(node));
                return;
            }
            if (IsGodotBelt(symbol))
            {
                GodotLearnBelt(f, IsWritten(node));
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
                || GodotLearnRay(f, node, symbol, receiver) || GodotLearnGround(f, symbol, receiver, node) || GodotLearnTiles(f, symbol, receiver, node))
                return;

            LearnAngles(f, node, symbol, receiver);
            if (self && nodeType != null)
            {
                string kind = GodotBodyKind(nodeType);
                bool write = IsWritten(node);
                var acc = write ? Access.Write : Access.Read;
                if (symbol.Name is "Position" or "GlobalPosition" or "Quaternion" or "Basis" or "Scale" or "GlobalBasis" || IsAngles(symbol.Name)
                    || symbol.Name is "GlobalTransform" or "Transform" && !write)
                {
                    // The rotation in the world takes what is above the node, asked of the World (Godot.Hierarchy)
                    if (kind == "" && (symbol.Name is "GlobalRotation" or "GlobalRotationDegrees" or "GlobalBasis" || symbol.Name == "GlobalTransform" && !GodotOriginRead(node)))
                        Asks(f, Access.Read);
                    if (kind is "Dynamic3D" or "Static3D" or "Kinematic3D" or "Character3D" or "Area3D")
                        f.GodotBody3D = Max(f.GodotBody3D, acc);
                    else if (kind is "Dynamic2D" or "Static2D" or "Kinematic2D" or "Character2D" or "Area2D")
                        f.GodotBody2D = Max(f.GodotBody2D, acc);
                    else
                    {
                        f.Transform = Max(f.Transform, acc);
                        if (nodeType is INamedTypeSymbol plain) godotPlaces.Add((plain, f, node));
                        if (GodotOnParent(symbol))
                        {
                            godotLocals.Add((nodeType, f));
                            if (OnPlain(nodeType)) Asks(f, acc);
                        }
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
            else if (receiver != null && (symbol.Name is "Position" or "GlobalPosition" or "Quaternion" or "LinearVelocity" or "AngularVelocity" || IsAngles(symbol.Name)
                || symbol.Name == "Velocity" && GodotCharacterOf(f.Model.GetTypeInfo(receiver).Type) != null
                || GodotBasisPart(node, symbol) || GodotTransformWhole(node, symbol)))
            {
                f.World = Max(f.World, IsWritten(node) ? Access.Write : Access.Read);
                if ((symbol.Name is "Position" or "GlobalPosition" or "Quaternion" || IsAngles(symbol.Name) || GodotBasisPart(node, symbol) || GodotTransformWhole(node, symbol))
                    && f.Model.GetTypeInfo(receiver).Type is INamedTypeSymbol other && IsIdentity(other) && GodotBodyKind(other) == "")
                {
                    (godotReferencedTransforms ??= new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default)).Add(other);
                    godotPlaces.Add((other, f, node));
                    if (GodotOnParent(symbol)) godotLocals.Add((other, f));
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
                // (an action is the player's input's, which LearnScreen has: Godot.InputMap)
                if (ActionReadOf(call, f.Model) is ActionRead read && ActionRefused(read, f.Model) == null)
                    return;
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
            if (keptAngles.Count > 0 && self && LetsGo(call, f.Model, out _) && KeepsAngles(f, receiver))
                f.GodotAngles = Access.Write;

            if (IsGodotCanProcess(method) || IsGodotProcessDeferred(call, method, f.Model))
            {
                GodotLearnProcess(f, self, method.Name == "SetDeferred");
                return;
            }
            if (IsGodotMonitoringDeferred(call, method, f.Model))
            {
                GodotLearnMonitoring(f, self, true);
                return;
            }
            if (GodotBeltDeferred(call, method, f.Model) != null)
            {
                GodotLearnBelt(f, true);
                return;
            }
            if (GodotLearnShapeSearch(f, call) || receiver != null && GodotLearnShape(f, f.Model.GetTypeInfo(receiver).Type, method.Name == "SetDeferred")
                || GodotLearnRayCall(f, method, receiver, call) || GodotLearnGround(f, method, receiver, call) || GodotLearnTiles(f, method, receiver, call))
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
            if (IsGodotHierarchyCall(method) || GodotAddsBy(call, method) != null)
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
                return;
            }
            if (method.Name is "ApplyCentralImpulse" or "ApplyImpulse" or "ApplyCentralForce" or "ApplyForce" or "ApplyTorque" or "ApplyTorqueImpulse")
            {
                if (method.Name is "ApplyImpulse" or "ApplyForce") // By where its weight is (Godot.PushAt)
                {
                    if (method.ContainingType.Name.EndsWith("2D", StringComparison.Ordinal)) Raise(ref f.Physics2D, Access.Read);
                    else Raise(ref f.Physics, Access.Read);
                }
                f.Time = true; // A force lasts a tick, and an impulse is damped by its length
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
            if (f.GodotBody3D != Access.None) bind("Box3D.Body", f.BodyName, f.GodotBody3D);
            if (f.GodotBody2D != Access.None) bind("Box2D.Body", f.BodyName, f.GodotBody2D);
            if (f.GodotAngles != Access.None) bind(GodotPutFlat(f.Identity ?? f.Components.FirstOrDefault()?.Type) ? "Godot.KeptAngle" : "Godot.KeptAngles", f.AnglesName, f.GodotAngles);
            if (f.GodotChar3D != Access.None) bind("Godot.Character3D", f.CharacterName, f.GodotChar3D);
            if (f.GodotChar2D != Access.None) bind("Godot.Character2D", f.CharacterName, f.GodotChar2D);
            if (f.GodotVehicle != Access.None) bind("Vehicles.Vehicle", f.VehicleName, f.GodotVehicle);
            if (f.GodotLayers != Access.None) bind("Godot.Layers", f.LayersName, f.GodotLayers);
            if (f.GodotLayers == Access.Write)
            {
                string box = IsGodot2DBody(f.Identity) ? "Box2D" : IsGodot3DBody(f.Identity) ? "Box3D" : (godotHas2D ? "Box2D" : "Box3D");
                bind(box + ".CollisionFilter", f.FilterName, Access.Write);
            }
        }

        // ...and what the code being lowered has them as
        string BodyHere => code.BodyName;
        string CharacterHere => code.CharacterName;
        string VehicleHere => code.VehicleName;
        string LayersHere => code.LayersName;
        string FilterHere => code.FilterName;
        string AnglesHere => code.AnglesName;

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
            if (self ? OnPlain(GodotReceiverType(code, node)) : plainParents != null)
            {
                string on = Use("GodotBasisOn",
                    "// Godot's Node3D.Basis of a node that may be on a plain one, times a direction: scaled, then turned\n" +
                    "float3 GodotBasisOn(World world, Entity e, Transform transform, float3 v)\n" +
                    "{\n" +
                    "    return Math.Rotate(PlainParents.GodotTurn(world, e, transform), PlainParents.GodotScale(world, e, transform) * v);\n" +
                    "}\n");
                string whose = self ? OwnEntity(basis) : EntityText(node);
                if (self || !GodotDoes(node))
                    return on + "(" + TheWorld(basis) + ", " + whose + ", " + (self ? code.TransformName : GodotTransformRead(node, basis, whose)) + ", " + v + ")";
                return Use("GodotBasisOf", // (asked for once)
                    "float3 GodotBasisOf(World world, Entity e, float3 v) { return GodotBasisOn(world, e, world.Get<Transform>(e), v); }\n")
                    + "(" + TheWorld(basis) + ", " + whose + ", " + v + ")";
            }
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
                if (code.GodotBody3D != Access.None) return BodyHere + ".rotation";
                if (code.Transform != Access.None) return GodotOwnPlace(receiver, at, "localRotation");
                return "quaternion.identity";
            }
            if (receiver != null)
            {
                var rtype = model.GetTypeInfo(receiver).Type;
                string ent = EntityText(receiver);
                if (HasBody3D(rtype)) return GodotRead("Box3D.Body", receiver, at, ent) + ".rotation";
                return GodotItsPlace(receiver, at, ent, "localRotation");
            }
            return null;
        }

        // A node's rotation in the world: a body's is its own; a Transform's is what is above it (world.ParentToWorld),
        // then its own, as Godot tells a turn from the whole (packages/godot/math.purr).
        string GodotWorldRotationExpr(ExpressionSyntax receiver, SyntaxNode at)
        {
            if (SelfEntity(receiver, code))
            {
                if (code.GodotBody3D != Access.None) return BodyHere + ".rotation";
                if (code.Transform == Access.None) return "quaternion.identity";
                return "Godot.GlobalTurn(" + TheWorld(at) + ".ParentToWorld(" + OwnEntity(at) + "), " + code.TransformName + ")";
            }
            if (receiver != null)
            {
                var rtype = model.GetTypeInfo(receiver).Type;
                string ent = EntityText(receiver);
                if (HasBody3D(rtype)) return GodotRead("Box3D.Body", receiver, at, ent) + ".rotation";
                return "Godot.GlobalTurn(" + TheWorld(at) + ".ParentToWorld(" + ent + "), " + GodotTransformRead(receiver, at, ent) + ")";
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
        string GodotRotationAssignment(AssignmentExpressionSyntax a) => GodotAnglesSet(a, a.Left, a.OperatorToken.Text.TrimEnd('='), () => Expression(a.Right));

        string GodotAnglesSet(ExpressionSyntax a, ExpressionSyntax left, string op, Func<string> by)
        {
            if (!IsGodotHost || code == null || !(model.GetSymbolInfo(Strip(left)).Symbol is IPropertySymbol p)
                || !IsGodot(p.ContainingType) || !(p.ContainingType.Name is "Node3D" or "Node2D") || !IsAngles(p.Name))
                return null;
            bool flat = p.ContainingType.Name == "Node2D";
            var of = Strip(left) is MemberAccessExpressionSyntax m ? m.Expression : null;
            if (!SelfEntity(of, code))
                return null;
            var nodeType = GodotReceiverType(code, of);
            if (nodeType == null) return null;
            string kind = GodotBodyKind(nodeType);
            bool body = kind != "";
            bool world = AnglesInWorld(p.Name);
            string held = world ? null : KeptOf(of, a);
            // A 2D body's angle is a number, set as any other
            if (flat && body && held == null && !AnglesInDegrees(p.Name))
                return null;
            string target = flat && body ? BodyHere + ".angle" : body ? BodyHere + ".rotation" : code.TransformName + ".localRotation";
            string value = by();
            if (op != "")
            {
                if (world && !body || !(op is "+" or "-" or "*" or "/"))
                    return RefuseAt(a, "PCS0515", $"Set all of `{left}` at once: `{left} = ...;`. Calculate the new angles first.");
                value = GodotOwnAngles(Strip(left), p.Name) + " " + op + " (" + value + ")";
            }
            value = GodotRadians(p.Name, value);
            string turned = held != null ? (flat && body ? "Godot.Faced(" : "Godot.Turned(") + held + ", " + value + ")" : flat && body ? value : (flat ? "Godot.Turn" : "quaternion.Euler") + "(" + value + ")";
            if (world && !body)
                turned = "Godot.TurnUnder(" + TheWorld(a) + ".ParentToWorld(" + OwnEntity(a) + "), " + (flat ? value : turned) + ")";
            else if (!body && OnPlain(nodeType))
                return GodotPlainPut(TheWorld(a), OwnEntity(a), code.TransformName, "localRotation", turned);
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
                    case "Rewind": return BodyHere + ".rewind";
                }
            }
            if (!IsGodot(owner) || symbol.IsStatic) return null;
            return GodotOwnProperty(id, symbol.Name);
        }

        // The code's own node's angles by Godot's name, as they are read: Node3D's are the same signed Y-X-Z radians as
        // Quaternion.GetEuler()'s
        string GodotOwnAngles(SyntaxNode at, string name)
        {
            var node = (at as MemberAccessExpressionSyntax)?.Expression;
            var type = GodotReceiverType(code, node);
            bool flat = IsGodotFlat(type), world = AnglesInWorld(name);
            string held = KeptOf(node, at);
            if (HasBody2D(type)) return GodotAngles(name, BodyHere + ".angle", true, true, held);
            if (flat && world) return GodotAngles(name, "Godot.GlobalAngle(" + TheWorld(at) + ".ParentToWorld(" + OwnEntity(at) + "), " + code.TransformName + ")", true, true, null);
            return GodotAngles(name, IsGodot3DBody(type) ? BodyHere + ".rotation" : world ? GodotWorldRotationExpr(node, at) : GodotOwnPlace(node, at, "localRotation"), false, flat, held);
        }

        string GodotOwnProperty(SyntaxNode at, string name)
        {
            if (code == null) return null;
            var of = (at as MemberAccessExpressionSyntax)?.Expression;
            var nodeType = GodotReceiverType(code, of);
            if (nodeType == null) return null;
            string kind = GodotBodyKind(nodeType);
            bool is3D = kind is "Dynamic3D" or "Static3D" or "Kinematic3D" or "Character3D" or "Area3D";
            bool is2D = kind is "Dynamic2D" or "Static2D" or "Kinematic2D" or "Character2D" or "Area2D";
            bool flat = IsGodotFlat(nodeType);
            if (GodotSaid.TryGetValue(name, out var said) && IsGodotCar(nodeType))
                return at is ExpressionSyntax told && IsWritten(told) ? GodotVehicleWritten(told, name) : VehicleHere + "." + said.Field;
            switch (name)
            {
                case "Position":
                case "GlobalPosition":
                    if (is3D || is2D) return BodyHere + ".position";
                    // `Position` is the node's place under its parent; `GlobalPosition` its place in the world, which
                    // Purr's Transform reads and sets as `position` (set: worked out again under the parent)
                    return (name == "GlobalPosition" ? code.TransformName + ".position" : GodotOwnPlace(of, at, "localPosition")) + (flat ? ".xy" : "");
                case "Quaternion":
                    if (is3D) return BodyHere + ".rotation";
                    return GodotOwnPlace(of, at, "localRotation");
                case "Rotation":
                case "RotationDegrees":
                case "GlobalRotation":
                case "GlobalRotationDegrees":
                    return is2D && at is ExpressionSyntax place && IsWritten(place) ? BodyHere + ".angle" : GodotOwnAngles(at, name);
                case "Scale":
                    if (kind != "")
                        return RefuseAt(at, "PGC0003", "`Scale` of a physics body isn't part of the match. To resize it, " + (kind.StartsWith("Dynamic", StringComparison.Ordinal) || kind.StartsWith("Character", StringComparison.Ordinal)
                            ? "give it a collision shape of each size, and set `Disabled` on all but the one it has now."
                            : "put it under a SimulatedIdentity and scale that: the body goes with it."));
                    return GodotOwnPlace(of, at, "localScale") + (flat ? ".xy" : "");
                case "LinearVelocity":
                    if (is3D || is2D) return BodyHere + ".velocity";
                    break;
                case "AngularVelocity":
                    if (is3D) return BodyHere + ".angularVelocity";
                    if (is2D) return BodyHere + ".spin";
                    break;
                case "Velocity":
                    if (kind == "Character3D" || kind == "Character2D") return CharacterHere + ".velocity";
                    break;
                case "CollisionLayer":
                    return "int(" + LayersHere + ".layer)";
                case "CollisionMask":
                    return "int(" + LayersHere + ".mask)";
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
                        return self ? BodyHere + ".rewind" : GodotRead(HasBody2D(model.GetTypeInfo(ReceiverOf(m)).Type) ? "Box2D.Body" : "Box3D.Body", ReceiverOf(m), m, EntityText(ReceiverOf(m))) + ".rewind";
                }
            }
            if ((GodotProcessRead(m, symbol) ?? GodotMonitoringRead(m, symbol) ?? GodotBeltRead(m, symbol)) is string turned)
                return turned;
            if (GodotShapeSizeRead(m) is string sized)
                return sized;
            if (code != null && IsGodot(owner) && GodotTileRead(m, symbol) is string tiled) // (Godot.Tiles)
                return tiled;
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
                            return GodotItsPlace(ReceiverOf(m), m, ent, "localPosition") + (flat ? ".xy" : "");
                        case "Rotation":
                        case "RotationDegrees":
                        case "GlobalRotation":
                        case "GlobalRotationDegrees":
                            string held = KeptOf(ReceiverOf(m), m);
                            if (held != null && !AnglesInWorld(symbol.Name) && GodotDoes(ReceiverOf(m)))
                                return GodotAnglesFound(symbol.Name, ReceiverOf(m), m, b2 || flat, b2, b3);
                            if (b2) return GodotAngles(symbol.Name, GodotRead("Box2D.Body", ReceiverOf(m), m, ent) + ".angle", true, true, held);
                            if (b3) return GodotAngles(symbol.Name, GodotRead("Box3D.Body", ReceiverOf(m), m, ent) + ".rotation", false, false, held);
                            // (a flipped 2D node's, or one's under one, is told by where its x axis points)
                            if (flat && AnglesInWorld(symbol.Name))
                                return GodotAngles(symbol.Name, "Godot.GlobalAngle(" + TheWorld(m) + ".ParentToWorld(" + ent + "), " + GodotTransformRead(ReceiverOf(m), m, ent) + ")", true, true, null);
                            return GodotAngles(symbol.Name, AnglesInWorld(symbol.Name) ? GodotWorldRotationExpr(ReceiverOf(m), m) : GodotRotationExpr(ReceiverOf(m), m), false, flat, held);
                        case "Quaternion":
                            if (b3) return GodotRead("Box3D.Body", ReceiverOf(m), m, ent) + ".rotation";
                            return GodotItsPlace(ReceiverOf(m), m, ent, "localRotation");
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
            // (one a local is declared with, or that is added where it's made, is written with its lines: GodotSpawnLine)
            if (IsGodotInstantiate(method))
                return GodotMadeValue(call);
            var receiver = ReceiverOf(call);
            bool self = code != null && SelfEntity(receiver, code);

            if (receiver != null && IsGodot(owner) && GodotPartRefused(call, model.GetTypeInfo(receiver).Type, receiver) is string part)
                return part;
            if (GodotProcessCall(call, method) is string turned)
                return turned;
            if (receiver != null && code != null && IsGodot(owner) && IsGodotWheel(model.GetTypeInfo(receiver).Type)
                && GodotWheelCall(call, method, receiver) is string wheel)
                return wheel;
            if (GodotSought(call, model) is string sought)
                return GodotShapeSearch(call, method, sought);
            if (receiver != null && code != null && IsGodot(owner) && IsGodotShape(model.GetTypeInfo(receiver).Type))
                return GodotShapeCall(call, method, receiver);
            if (receiver != null && code != null && (GodotRayCall(call, method, receiver) ?? GodotGroundCall(call, method, receiver) ?? GodotTileCall(call, method)) is string asked)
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
                string freed = self ? OwnEntity(call) : EntityText(receiver);
                return GodotPartOf(receiver) is INamedTypeSymbol component ? GodotPartFreed(call, receiver, freed, component) : freed + ".Destroy()";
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
                        return "Godot.MoveAndSlide(" + (char3D ? code.PhysicsName : code.Physics2DName) + ", " + BodyHere + ", " + CharacterHere + ", " + code.TimeName + ".dt)";
                    case "IsOnFloor": return CharacterHere + ".onFloor";
                    case "IsOnWall": return CharacterHere + ".onWall";
                    case "IsOnCeiling": return CharacterHere + ".onCeiling";
                    case "IsOnFloorOnly": return $"({CharacterHere}.onFloor && !{CharacterHere}.onWall && !{CharacterHere}.onCeiling)";
                    case "IsOnWallOnly": return $"({CharacterHere}.onWall && !{CharacterHere}.onFloor && !{CharacterHere}.onCeiling)";
                    case "IsOnCeilingOnly": return $"({CharacterHere}.onCeiling && !{CharacterHere}.onFloor && !{CharacterHere}.onWall)";
                    case "GetFloorNormal": return CharacterHere + ".floorNormal";
                    case "GetWallNormal": return CharacterHere + ".wallNormal";
                    case "GetPlatformVelocity": return CharacterHere + ".floorVelocity";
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
                    string targetExpr = self ? $"{LayersHere}.{prop}" : $"{TheWorld(call)}.Get<Godot.Layers>({EntityText(receiver)}).{prop}";
                    return "((" + targetExpr + " & " + bit + ") != 0)";
                }
                var valConst = model.GetConstantValue(args[1].Expression);
                if (!valConst.HasValue || !(valConst.Value is bool on))
                    return RefuseAt(call, "PGC0003", $"`{method.Name}` needs a constant `true` or `false`.");
                return on ? $"{LayersHere}.{prop} = {LayersHere}.{prop} | {bit}" : $"{LayersHere}.{prop} = {LayersHere}.{prop} & ~{bit}";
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

        // The lines of a block, or of a `case`
        static SyntaxList<StatementSyntax> StatementsIn(SyntaxNode at) =>
            at is BlockSyntax block ? block.Statements : at is SwitchSectionSyntax section ? section.Statements : default;

        // Only reached for an AddChild or an AddSibling of a node that no line of the simulation's has made, or that is added before
        string GodotUnfinishedSpawn(InvocationExpressionSyntax attach, string name)
        {
            var node = GodotAddedNode(attach);
            if (node != null && model.GetSymbolInfo(Uncast(node)).Symbol is ISymbol said && godotAgain.Contains(said))
                return "default";
            if (node != null && !(Strip(node) is BaseObjectCreationExpressionSyntax) && !IsNull(node) && (IsInstantiatedLocal(node) || IsGodotEntityValue(node)))
                return Refused(attach, $"`{Short(node)}` may be in the scene already, so `{Short(attach)}` can't add it. To put it under another node, use `{Short(node)}.Reparent(parent, false);`.");
            if (GodotInstantiates(node, model, out var made) && !IsGodotSpawned(made))
                return RefuseAt(attach, "PGC0003", GodotNotSpawned(made));
            return Refused(attach, $"`{name}` in simulated code adds a node made from a scene: `var node = Scene.Instantiate<T>();`, then `{name}(node);`. To add one only to show, use `View(() => ...)`.");
        }

        // A node that is being made, from its `Instantiate` to its Spawn
        sealed class GodotMaking
        {
            public GodotSpawn Lines;
            public LocalDeclarationStatementSyntax From;
            public ILocalSymbol Local;
            public INamedTypeSymbol Type;                                                    // What it's instantiated as
            public INamedTypeSymbol Root;                                                    // ...and what its scene's value says is at the root. null: anything
            public bool Refused;                                                             // (said, so nothing more is of its lines)
            public readonly List<GodotMadeWith> Said = new List<GodotMadeWith>();            // The scene, and what the node is made with, by the lines so far
            public readonly List<SyntaxNode> There = new List<SyntaxNode>();                 // Where its Spawn is written
            public readonly HashSet<SyntaxNode> Taken = new HashSet<SyntaxNode>();           // Lines after the one that adds it, in its Spawn
        }

        // What a line says a node is made with: `Name` is a field's of `Of`, or one of the Spawn's own ("position")
        sealed class GodotMadeWith
        {
            public SyntaxNode At;
            public INamedTypeSymbol Of;
            public string Name, Text;
            public Func<string> Type;         // (Purr's, for a local that keeps it)
            public Func<string, string> As;   // (from what the line gives it to what the Spawn takes)
            public bool Steady;               // It's the same wherever it is written
            public bool Does;                 // It does something besides, or may: it runs once, in its place among the others
            public string By = "PutUnder";    // (of what a node goes under: the function that puts it there, null for a body beside an owner, which Keeps alone)
            public bool Keeps;                // (...beside an owner, which may be the scene's own root: Godot.KeepBesideOwner)
            public bool Twice => By != null && Keeps;
            public Func<string, string> Kept; // (from an angle to the component that has it, for a node whose angles are kept)
            public bool Parts;                // (...of the owner of a component's node, which is that itself where it's a scene's root)

            public string Value => As?.Invoke(Text) ?? Text;
        }

        readonly Dictionary<LocalDeclarationStatementSyntax, GodotMaking> godotMaking = new Dictionary<LocalDeclarationStatementSyntax, GodotMaking>();

        // Whether a line runs only once `earlier` has, which is in the same lines or in those around them
        static bool FollowsIn(SyntaxNode line, SyntaxNode earlier) =>
            earlier.SpanStart <= line.SpanStart && (earlier.Parent is BlockSyntax or SwitchSectionSyntax ? line.Ancestors().Contains(earlier.Parent) : line == earlier);

        // A line of a scene being made, written: its Spawn's, or nothing yet. Any other line is as it always is, once what it needs is
        // there before it: the Spawn of a node it uses, and what the lines above it said of the others.
        bool GodotSpawnLine(StatementSyntax line, int depth)
        {
            if (!IsGodotHost || code == null) return false;
            var said = (line as ExpressionStatementSyntax)?.Expression;
            if (GodotTreeLine(line))
                return Nothing(AnotherName);
            var makings = godotMaking.Values.Where(of => of.From.SpanStart < line.SpanStart && FollowsIn(line, of.From)).ToList();
            if (makings.Any(making => making.Taken.Contains(line)))
            {
                if (!(line is LocalDeclarationStatementSyntax))
                    return Nothing(InItsSpawn);
                because = true; // (Purr by now, with the line that adds the node)
                return true;
            }
            int had = wrote;
            // (one that wrote what it works out has its lines)
            bool inSpawn(string why) => wrote > had || Nothing(why);
            // A node the line needs is there before it, whatever else the line says: `first.Target = second;`
            foreach (var making in makings)
                if (making.Lines.Before.Contains(line) && !making.Refused && !making.There.Contains(line))
                {
                    GodotSettle(line, making, depth);
                    if (making.Lines.Left == line && making.Lines.LeftBy != null)
                        GodotSayHanded(making.Lines.LeftBy);
                    else if (making.Lines.Left == line)
                        GodotSayLeft(line, making.Local);
                    if (making.Lines.Left == line && line is ExpressionStatementSyntax && GodotMayAdd(line, making.Local, model) != null)
                        return true;
                    GodotMake(making, line, true, depth);
                }
            if (line is LocalDeclarationStatementSyntax decl && IsGodotInstantiateDecl(decl, model)
                && model.GetDeclaredSymbol(decl.Declaration.Variables[0]) is ILocalSymbol local)
            {
                var value = decl.Declaration.Variables[0].Initializer.Value;
                GodotInstantiates(value, model, out var spawned);
                if (!IsGodotSpawned(spawned)) return false;
                GodotSettle(line, null, depth);
                godotMaking[decl] = GodotBegin(decl, decl, local, value, spawned, depth);
                return inSpawn(InItsSpawn);
            }
            if (GodotAddsNew(said, out _, out _) != null)
            {
                GodotSettle(line, null, depth);
                return GodotSpawnBody(said, depth);
            }
            foreach (var making in makings)
            {
                var lines = making.Lines;
                if (lines.Freed.Contains(line))
                {
                    GodotSettle(line, making, depth);
                    if (!making.Refused)
                        GodotDrop(making, line, depth);
                    return inSpawn("the node goes before anything put it in the match");
                }
                if (lines.With.Contains(line))
                {
                    if (making.Refused) return true;
                    GodotSettle(line, making, depth);
                    GodotSay(making, line, false, depth);
                    return inSpawn(InItsSpawn);
                }
                if (!lines.Adds.TryGetValue(line, out var with))
                    continue;
                if (making.Refused)
                {
                    making.Taken.UnionWith(with);
                    return true;
                }
                GodotSettle(line, making, depth);
                if (making.There.Any(there => FollowsIn(line, there)))
                {
                    GodotPutThere(GodotAddsCall(said), making.Type, depth);
                    return true;
                }
                GodotAdding(making, GodotAddsCall(said), line, depth, null);
                foreach (var after in with)
                {
                    if (after is LocalDeclarationStatementSyntax plain)
                    {
                        // (it's written here, once, so before that what the lines above it say)
                        if (plain.Declaration.Variables.Any(v => v.Initializer != null && GodotDoes(v.Initializer.Value)))
                            GodotKeepAll(making, after, depth);
                        Statement(after, depth);
                    }
                    else
                    {
                        From(after);
                        GodotSay(making, after, true, depth);
                    }
                    making.Taken.Add(after);
                }
                GodotMake(making, line, lines.Kept.Contains(line), depth);
                return true;
            }
            GodotSettle(line, null, depth);
            return GodotAsksFirst(said, depth) || GodotAddsMade(said, depth);
        }

        // `other?.AddChild(node);`: the call, and nothing of it where `other` is null, as C# works its arguments out only then
        bool GodotAsksFirst(ExpressionSyntax line, int depth)
        {
            if (!(line is ConditionalAccessExpressionSyntax maybe && GodotAddsCall(line) is InvocationExpressionSyntax call && GodotAddedNode(call) is ExpressionSyntax node)
                || GodotIsMade(node, model) == GodotMade.Never && !SelfEntity(node, code) && !IsGodotEntityValue(node))
                return false;
            var before = new List<string>();
            string there = WithAhead(line, before, () => GodotAsked(maybe));
            if (there == null)
                return false;
            foreach (var first in before)
                Line(depth, first);
            int within = there == "" ? depth : depth + 1;
            if (there != "")
            {
                Line(depth, "if (" + there + ")");
                Line(depth, "{");
            }
            if (!GodotSpawnBody(call, within))
            {
                before.Clear();
                string text = WithAhead(call, before, () => Expression(call));
                foreach (var first in before)
                    Line(within, first);
                Line(within, text + ";");
            }
            if (there != "")
                Line(depth, "}");
            return true;
        }

        // The test that each node before a `?.` is there, asked from the left. "" for one that always is, null for what has no test
        string GodotAsked(ConditionalAccessExpressionSyntax maybe)
        {
            var tests = new List<string>();
            for (SyntaxNode at = maybe; at is ConditionalAccessExpressionSyntax one; at = one.WhenNotNull)
            {
                if (IsGodotGetParent(one.Expression, model) || GodotTreeOf(one.Expression, model, out _) != GodotTree.None)
                    continue;
                if (!(Named(one.Expression) is Maybe there) || there.Read != null)
                    return null;
                if (there.There != null)
                    tests.Add(there.There);
            }
            return string.Join(" && ", tests);
        }

        // A line that needs a node in the match which isn't sure to be added
        void GodotSayLeft(StatementSyntax line, ILocalSymbol local)
        {
            string node = local.Name;
            if (GodotMayAdd(line, local, model) is ConditionalAccessExpressionSyntax maybe)
                GodotSayMayAdd(maybe, node);
            else if (GodotAddsIn(line, local, model))
                RefuseAt(line, "PGC0003", $"Not every way through `{Short(line)}` adds `{node}` to the scene. Instantiate the scene where the node is added, or call `{node}.QueueFree()` on each of the other ways.");
            else
                RefuseAt(line, "PGC0003", $"`{Short(line is ExpressionStatementSyntax said ? said.Expression : (SyntaxNode)line)}` needs `{node}` in the match, and not every way on from there adds it to the scene. Move this line below the one that adds `{node}`, or have each way call `AddChild({node})` or `{node}.QueueFree()`, with no return or wait before that.");
        }

        // `AddChild(Scene.Instantiate<T>())`: what instantiates it. null for anything else
        ExpressionSyntax GodotAddsNew(ExpressionSyntax line, out InvocationExpressionSyntax call, out INamedTypeSymbol type)
        {
            type = null;
            call = GodotAddsCall(line);
            return call != null && GodotAddedNode(call) is ExpressionSyntax node && GodotInstantiates(node, model, out type) && IsGodotSpawned(type) ? node : null;
        }

        // ...written, as a line or as the whole of a method: `void Drop() => AddChild(Scene.Instantiate<T>());`
        bool GodotSpawnBody(ExpressionSyntax line, int depth)
        {
            if (!IsGodotHost || code == null)
                return false;
            if (GodotAsksFirst(line, depth))
                return true;
            if (!(GodotAddsNew(line, out var call, out var type) is ExpressionSyntax node))
                return GodotAddsMade(line, depth);
            // (what it's called on is worked out before the node: `Nearest().AddChild(Pick().Instantiate<Unit>());`)
            var making = new GodotMaking { Type = type };
            GodotAdding(making, call, line, depth, () => GodotSayScene(making, line, node, depth));
            if (!making.Refused)
                GodotMake(making, line, false, depth);
            return true;
        }

        // Whether a line is written by GodotSpawnLine, or has lines before it from there
        bool IsGodotSpawnLine(StatementSyntax line) =>
            IsGodotHost && code != null && (line is ExpressionStatementSyntax said && (GodotAddsNew(said.Expression, out _, out _) != null || GodotAddedMade(said.Expression) != null)
                || godotMaking.Values.Any(making => making.Lines.With.Contains(line) || making.Lines.Before.Contains(line) || making.Lines.Freed.Contains(line) || making.Lines.Adds.ContainsKey(line)));

        // What the lines so far gave the nodes that are being made, worked out before `line`, which may change what they read:
        // `node.Number = Next; Next++; AddChild(node);`. `but`: the one the line is of
        void GodotSettle(StatementSyntax line, GodotMaking but, int depth)
        {
            foreach (var making in godotMaking.Values)
            {
                if (making == but || making.Refused || making.From.SpanStart >= line.SpanStart || !FollowsIn(line, making.From) || making.There.Any(there => FollowsIn(line, there)))
                    continue;
                if (making.Lines.Adds.Count == 0 && making.Lines.Before.Count == 0)
                    GodotDrop(making, line, depth);
                else
                    GodotKeepAll(making, line, depth);
            }
        }

        // What a node is made with so far, each in a local where a later line may change what it reads
        void GodotKeepAll(GodotMaking making, SyntaxNode line, int depth)
        {
            foreach (var said in making.Said.Where(said => !said.Steady && FollowsIn(line, said.At)).ToList())
                // (one that a later line says again: `node.Hp = Next(); node.Hp = 3;`)
                if (said.Name == "" || GodotSaidAgain(making, said))
                {
                    if (said.Does)
                        Line(depth, GodotDone(said));
                    making.Said.Remove(said);
                }
                else
                {
                    GodotKeep(making, said, depth);
                }
        }

        // Whether the Spawn at `spawn` has what `line` says: one above it, or right after the one that adds the node there
        static bool GodotSays(GodotSpawn lines, StatementSyntax spawn, SyntaxNode line) =>
            FollowsIn(spawn, line) || lines.Adds.TryGetValue(spawn, out var with) && with.Contains(line);

        // Whether no Spawn of a node has what a line says it's made with, as a later line that surely runs says it again in each
        bool GodotSaidAgain(GodotMaking making, GodotMadeWith said)
        {
            string what(SyntaxNode at) => !(at is ExpressionStatementSyntax { Expression: var one }) ? null
                : model.GetSymbolInfo(one is AssignmentExpressionSyntax set ? Strip(set.Left) : one).Symbol is not ISymbol symbol ? null
                : !IsGodot(symbol.ContainingType) ? symbol.Name : symbol.Name is "GlobalPosition" ? "Position" : IsAngles(symbol.Name) || symbol.Name == "Quaternion" ? "Rotation" : symbol.Name;
            if (making.From == null || !(what(said.At) is string its))
                return false;
            var lines = making.Lines;
            var spawns = lines.Before.Concat(lines.Adds.Keys).ToList();
            var says = lines.With.Concat(lines.Adds.Values.SelectMany(with => with)).Where(later => later.SpanStart > said.At.SpanStart && what(later) == its).ToList();
            // (a node is made by the first of its Spawns that a way through the lines comes to)
            return says.Count > 0 && !spawns.Any(spawn => GodotSays(lines, spawn, said.At) && !spawns.Any(other => other != spawn && FollowsIn(spawn, other)) && !says.Any(later => GodotSays(lines, spawn, later)));
        }

        // One that is freed and never added is no node of the match, but what the code works out for it still runs
        void GodotDrop(GodotMaking making, StatementSyntax line, int depth)
        {
            foreach (var said in making.Said.Where(said => said.Does && !said.Steady && FollowsIn(line, said.At)).ToList())
            {
                Line(depth, GodotDone(said));
                said.Steady = true;
            }
        }

        // A value whose working out does something, and which goes nowhere. (A scene's name is one only where a Prefab is asked for)
        string GodotDone(GodotMadeWith said) => "_ = " + (said.Text.Contains("GodotScenes.") ? GodotPicked(said.Text, null) : said.Text) + ";";

        // What a node is made with, in a local of its own from here on
        void GodotKeep(GodotMaking making, GodotMadeWith said, int depth)
        {
            string name = GodotFresh(said.At, (making.Local?.Name ?? "made") + char.ToUpperInvariant(said.Name[0]) + said.Name.Substring(1));
            Line(depth, said.Type() + " " + name + " = " + said.Text + ";");
            said.Text = name;
            said.Steady = true;
        }

        // A name of the lowering's own in a method, which no other one there has: the same for a node each time it is asked
        string GodotFresh(SyntaxNode at, string wanted)
        {
            if (godotFresh.TryGetValue((at, wanted), out var known))
                return known;
            var member = at.AncestorsAndSelf().OfType<MemberDeclarationSyntax>().First();
            if (!godotFreshIn.TryGetValue(member, out var taken))
                godotFreshIn[member] = taken = new HashSet<string>(StringComparer.Ordinal);
            string name = FreshName(at, wanted);
            for (int n = 2; !taken.Add(name); n++)
                name = FreshName(at, wanted + n);
            return godotFresh[(at, wanted)] = name;
        }

        readonly Dictionary<(SyntaxNode, string), string> godotFresh = new Dictionary<(SyntaxNode, string), string>();
        readonly Dictionary<SyntaxNode, HashSet<string>> godotFreshIn = new Dictionary<SyntaxNode, HashSet<string>>();

        // Whether working a value out may do more than read: its place among the others counts then
        bool GodotDoes(ExpressionSyntax value) =>
            NamedByTest(Strip(value)) != null ? false : // (worked out already, by the test of its `?.`)
            GodotLoaded(value, model) != null ? GodotLoadedDoes(value) : !OnlyReads(value) || value.DescendantNodesAndSelf().Any(at => at switch
            {
                AssignmentExpressionSyntax _ => true,
                PrefixUnaryExpressionSyntax step => step.IsKind(SyntaxKind.PreIncrementExpression) || step.IsKind(SyntaxKind.PreDecrementExpression),
                PostfixUnaryExpressionSyntax step => step.IsKind(SyntaxKind.PostIncrementExpression) || step.IsKind(SyntaxKind.PostDecrementExpression),
                InvocationExpressionSyntax _ => model.GetSymbolInfo(at).Symbol is IMethodSymbol { MethodKind: MethodKind.Ordinary or MethodKind.LocalFunction } called && called.DeclaringSyntaxReferences.Length > 0,
                SimpleNameSyntax _ => model.GetSymbolInfo(at).Symbol is IPropertySymbol property && (property.DeclaringSyntaxReferences.Length > 0 ? !IsAutoProperty(property) : property.IsStatic && property.ContainingType.Name == "Random"),
                _ => false,
            });

        // A value short enough to be written twice: a name, a field, a number, a vector of numbers
        static bool GodotShort(string text) =>
            text.All(c => char.IsLetterOrDigit(c) || c is '_' or '.' or '@' or '-') || text.StartsWith("float", StringComparison.Ordinal) && text.IndexOf('(') is 6 && text.EndsWith(")", StringComparison.Ordinal)
                && text.Substring(7, text.Length - 8).All(c => char.IsDigit(c) || c is '.' or '-' or ',' or ' ' or 'f');

        // What `AddChild(node, ...)` works out, in the order C# has them: what the node goes under, or beside, then the node itself
        // (`node`, where the call makes it), and any other argument that does something
        void GodotAdding(GodotMaking making, InvocationExpressionSyntax call, SyntaxNode at, int depth, Action node)
        {
            void done(ExpressionSyntax value, Func<string> text) => making.Said.Add(new GodotMadeWith { At = at, Name = "", Text = GodotValue(making, at, value, depth, text), Does = true });
            var receiver = ReceiverOf(call);
            GodotMadeWith above = null;
            if (receiver == null)
                above = GodotAbove(call, making.Type, at);
            else
                GodotValue(making, at, receiver, depth, () => (above = GodotAbove(call, making.Type, at))?.Text);
            if (above != null)
                making.Said.Add(above);
            else if (receiver != null && GodotDoes(receiver) && GodotTreeOf(receiver, model, out _) is GodotTree.None or GodotTree.Owner) // (a body goes under nothing in the match)
                done(receiver, () => EntityText(receiver));
            var added = GodotAddedNode(call);
            foreach (var argument in call.ArgumentList.Arguments)
                if (argument.Expression == added)
                    node?.Invoke();
                else if (GodotDoes(argument.Expression))
                    done(argument.Expression, () => Expression(argument.Expression));
        }

        // A value's text, once the lines it needs before it are written (Lowerer.Ahead.cs), and before those what the node is made
        // with so far, where the order can be seen
        string GodotValue(GodotMaking making, SyntaxNode at, ExpressionSyntax value, int depth, Func<string> text)
        {
            var before = new List<string>();
            string written = WithAhead(value, before, text);
            if (before.Count > 0 && (GodotDoes(value) || making.Said.Any(one => one.Does)))
                GodotKeepAll(making, at, depth);
            foreach (var line in before)
                Line(depth, line);
            return written;
        }

        // What the node a line adds goes under, or beside, null for nothing (GodotAddedTo)
        GodotMadeWith GodotAbove(InvocationExpressionSyntax call, INamedTypeSymbol made, SyntaxNode at)
        {
            var receiver = ReceiverOf(call);
            if (GodotTreeOf(receiver, model, out var owned) is var tree && tree != GodotTree.None)
                return GodotAboveTree(call, tree, owned, made, at);
            var method = (IMethodSymbol)model.GetSymbolInfo(call).Symbol;
            bool beside = GodotAddsBy(call, method) == "AddSibling";
            string to = GodotAddedTo(call, method, made);
            // `GetParent().AddChild(node)`: beside this one, whose parent may be a node the match has nothing of
            if (to != null && !beside && GodotParentAsked(receiver) is InvocationExpressionSyntax parent)
            {
                beside = true;
                receiver = ReceiverOf(parent);
                to = GodotHierarchyEntity(call, receiver, false);
            }
            if (to != null && beside)
                NoteBeside(made, receiver == null || Strip(receiver) is ThisExpressionSyntax ? code.Identity : model.GetTypeInfo(receiver).Type);
            return to == null ? null : new GodotMadeWith { At = at, Name = beside ? "sibling" : "parent", Text = to, Type = () => "Entity", Steady = SelfEntity(receiver, code) || IsGodotSteadyName(receiver), Does = receiver != null && GodotDoes(receiver), By = beside ? "PutBeside" : "PutUnder" };
        }

        // The lines that put a made node there (packages/godot/scenes.purr). A node at the top of the scene is under nothing, and
        // so is what is beside it
        void GodotPut(GodotMadeWith above, string node, SyntaxNode at, int depth)
        {
            string of = $"({TheWorld(at)}, {node}, {above.Text}{(above.Parts ? ", true" : "")});";
            if (above.By != null)
                Line(depth, "Godot." + above.By + of);
            if (above.Keeps)
                Line(depth, "Godot.KeepBesideOwner" + of);
        }

        // A local or a parameter that is one thing all through: no line gives it another
        bool IsGodotSteadyName(ExpressionSyntax e) => e != null && (NamedByTest(Strip(e)) != null || model.GetSymbolInfo(Strip(e)).Symbol is ISymbol name && name is ILocalSymbol or IParameterSymbol { RefKind: RefKind.None } && !GodotGivenAgain(name, model));

        // `AddChild(node, ...)` of a node that is in the match already
        void GodotPutThere(InvocationExpressionSyntax call, INamedTypeSymbol type, int depth)
        {
            int had = wrote;
            var node = GodotAddedNode(call);
            var made = new GodotMadeWith { At = call, Name = "node", Type = () => IsIdentity(type) ? "Entity<" + ComponentName(type) + ">" : "Entity", Steady = IsGodotSteadyName(node), Does = GodotDoes(node) };
            var making = new GodotMaking { Type = type };
            GodotAdding(making, call, call, depth, () =>
            {
                made.Text = GodotValue(making, call, node, depth, () => EntityText(node));
                making.Said.Add(made);
            });
            var said = making.Said;
            GodotMadeWith above = said.FirstOrDefault(one => one.Name is "parent" or "sibling"), goes = said.FirstOrDefault(one => one.Name == "goes");
            // Each is worked out once, in the order they're written, where one may change what another reads
            var last = said.LastOrDefault(one => one.Does);
            foreach (var one in said)
                if (one.Name == "" || one == made && above == null && goes == null)
                {
                    // (a call of the game's is a line as it is, and `if (Held.TryGetValue(id, out var ball)) AddChild(ball);` names it here alone)
                    if (one.Does || one == made && GodotOnlyHere(node))
                        Line(depth, one == made && Uncast(node) is InvocationExpressionSyntax asked && model.GetSymbolInfo(asked).Symbol is IMethodSymbol { DeclaringSyntaxReferences: { Length: > 0 } } ? one.Text + ";" : GodotDone(one));
                }
                else if (!one.Steady && last != null && (one == made ? said.IndexOf(one) < said.IndexOf(last) : one != last || !made.Steady || one.Twice))
                {
                    GodotKeep(making, one, depth);
                }
            if (above != null)
                GodotPut(above, made.Text, call, depth);
            if (goes != null)
                Line(depth, goes.As(made.Text));
            if (above == null && wrote == had)
                Because("the node is in the match by then, and what it's added under isn't");
        }

        // `node`, a local from an `out var` that nothing else reads
        bool GodotOnlyHere(ExpressionSyntax node) =>
            Uncast(node) is IdentifierNameSyntax name && model.GetSymbolInfo(name).Symbol is ILocalSymbol local
            && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SingleVariableDesignationSyntax { Parent: DeclarationExpressionSyntax }
            && name.FirstAncestorOrSelf<MemberDeclarationSyntax>() is SyntaxNode within && within.DescendantNodes().OfType<IdentifierNameSyntax>().Count(id => id.Identifier.ValueText == local.Name && Same(model.GetSymbolInfo(id).Symbol, local)) == 1;

        GodotMaking GodotBegin(SyntaxNode at, LocalDeclarationStatementSyntax decl, ILocalSymbol local, ExpressionSyntax instantiated, INamedTypeSymbol spawned, int depth)
        {
            var making = new GodotMaking { From = decl, Local = local, Type = spawned };
            if (decl != null)
            {
                var lines = StatementsIn(decl.Parent);
                making.Lines = GodotSpawnLines(lines, lines.IndexOf(decl), local, model);
                if (making.Lines.Adds.Count == 0 && making.Lines.Freed.Count == 0 && !GodotGoesOn(instantiated, model))
                {
                    RefuseAt(instantiated, "PGC0003", GodotNeverAdded(local.Name));
                    making.Refused = true;
                    return making;
                }
                GodotSaySeen(GodotWaysOf(lines.Skip(lines.IndexOf(decl) + 1), local, model), model);
            }
            GodotSayScene(making, at, instantiated, depth);
            return making;
        }

        // The scene a node is made from: the first thing it's made with, but for what `AddChild` of a new one is called on
        void GodotSayScene(GodotMaking making, SyntaxNode at, ExpressionSyntax instantiated, int depth)
        {
            string scene = GodotValue(making, at, instantiated, depth, () => GodotSceneText(instantiated, IsIdentity(making.Type) ? making.Type : null, out making.Root));
            making.Refused = scene == null;
            if (scene != null)
                making.Said.Add(new GodotMadeWith { At = at, Name = "scene", Text = scene, Type = () => GodotPrefabOf(making.Root), Steady = GodotSceneSteady(instantiated), Does = GodotScenesOf(instantiated).Any(GodotDoes) });
        }

        // One line that says what a node is made with. `added`: it's in the scene by then
        void GodotSay(GodotMaking making, StatementSyntax line, bool added, int depth)
        {
            var said = ((ExpressionStatementSyntax)line).Expression;
            void say(string name, ExpressionSyntax value, ITypeSymbol type, Func<string, string> with = null, INamedTypeSymbol of = null, ISymbol symbol = null, string angles = "") =>
                making.Said.Add(new GodotMadeWith { At = line, Of = of, Name = name, Text = GodotValue(making, line, value, depth, () => GodotRadians(angles, Expression(value))), Type = () => TypeOf(symbol, type, line), As = with, Steady = IsSteady(value), Does = GodotDoes(value) });
            if (said is AssignmentExpressionSyntax set)
            {
                var member = (MemberAccessExpressionSyntax)Strip(set.Left);
                var type = model.GetTypeInfo(set.Left).Type;
                var symbol = model.GetSymbolInfo(member).Symbol;
                bool flat = IsGodotFlat(making.Type), body = HasBody2D(making.Type);
                switch (IsGodot(symbol?.ContainingType) ? member.Name.Identifier.ValueText : "")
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
                    case "Rotation" or "RotationDegrees" or "GlobalRotation" or "GlobalRotationDegrees":
                        string its = member.Name.Identifier.ValueText;
                        say(added && AnglesInWorld(its) ? "turn" : "rotation", set.Right, type,
                            body ? null : flat ? (Func<string, string>)(by => "Godot.Turn(" + by + ")") : by => "quaternion.Euler(" + by + ")", angles: its);
                        if (!AnglesInWorld(its) && KeepsAngles(code, member.Expression))
                            making.Said[making.Said.Count - 1].Kept = by => GodotAnglesMade(flat || body, body, by);
                        return;
                    case "LinearVelocity":
                    case "Velocity" when GodotWalks(making.Type) != null:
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
                say(member.Name.Identifier.ValueText, set.Right, type, null, Lineage(making.Type).FirstOrDefault(of => Same(of, symbol?.ContainingType)) ?? making.Type, symbol);
                return;
            }
            var call = (InvocationExpressionSyntax)said;
            bool owned = model.GetSymbolInfo(call).Symbol.Name == "GiveOwnership";
            var given = ArgumentFor(call, (IMethodSymbol)model.GetSymbolInfo(call).Symbol, owned ? 0 : 1);
            say(owned ? "owner" : "chunk", given, model.GetTypeInfo(given).Type);
        }

        // Where the match has how a node instantiated as the type walks: a character's class, or Godot's own. null for any other
        static string GodotWalks(ITypeSymbol type) =>
            GodotCharacterOf(type) ?? (IsGodot(type) && type.Name is "CharacterBody3D" or "CharacterBody2D" ? "Godot.Character" + type.Name.Substring(type.Name.Length - 2) : null);

        // A making's Spawn, before `line` or where it is: `Entity<Box> box = Spawn(spawner.BoxScene, Box { Hp = 3 }, ...)`, with what
        // the code set and nothing else, as the prefab has the rest (the addon bakes it). A component the scene's type doesn't say is
        // on its root is `ifPresent:`, as Godot's own error for a scene that has another class there is the bake's to say.
        // Then what it's added under has it (packages/godot/scenes.purr). `named`: a later line has it
        void GodotMake(GodotMaking making, SyntaxNode line, bool named, int depth)
        {
            making.There.Add(line);
            var type = making.Type;
            var at = (SyntaxNode)making.From ?? line;
            From(at);
            string local = making.Local?.Name ?? "made";
            var said = making.Said.Where(one => one.At == line || FollowsIn(line, one.At) || line is StatementSyntax spawn && making.Lines != null && GodotSays(making.Lines, spawn, one.At)).ToList();
            // (the last wins)
            GodotMadeWith last(params string[] names) => said.LastOrDefault(one => one.Of == null && names.Contains(one.Name));
            GodotMadeWith scene = last("scene"), above = last("parent", "sibling"), goes = last("goes"), place = last("position", "place"), turn = last("rotation", "turn"), speed = last("velocity"), spin = last("spin"),
                mode = last("mode"), owner = last("owner"), chunk = last("chunk");
            var fields = Lineage(type).Reverse().Select(of => (Of: of, Set: said.Where(one => Same(one.Of, of)).GroupBy(one => one.Name).Select(one => one.Last()).OrderBy(one => said.IndexOf(one)).ToList()))
                .Where(of => of.Set.Count > 0).ToList();
            string walks = GodotWalks(type);
            bool flat = IsGodotFlat(type), body = HasBody2D(type) || HasBody3D(type), is2D = flat || HasBody2D(type);
            string box = is2D ? "Box2D" : "Box3D";
            // A plain class's place is its Transform's, or its body's where the scene has it on one
            bool onBody = !body && (place != null || turn != null) && (is2D ? godotHas2D || !godotHas3D : godotHas3D || !godotHas2D), sure = is2D ? godotHas2D : godotHas3D;
            // Set in the world once it's under another: as that has it
            bool placed = !body && above?.By != null && place?.Name == "place", turned = !body && above?.By != null && turn?.Name == "turn";

            // Each value is worked out once, in the order the C# has them, wherever in the Spawn it goes
            var order = new List<GodotMadeWith> { scene };
            order.AddRange(fields.SelectMany(of => of.Set));
            order.AddRange(new[] { placed || turned ? above : null, place, turn, walks == null ? speed : null, spin, walks == null ? null : speed, mode, owner, chunk, placed || turned ? null : above }.Where(one => one != null));
            bool twicePlaced = onBody && place != null && (placed || !GodotShort(place.Text)), twiceTurned = onBody && turn != null && (turned || !GodotShort(turn.Text)),
                twiceAbove = above != null && (placed || turned || above.Twice) && !GodotShort(above.Text), twiceSet = turn?.Kept != null && !GodotShort(turn.Text);
            if (said.Any(one => one.Does) && (twicePlaced || twiceTurned || twiceAbove || twiceSet || !said.Where(one => !one.Steady).SequenceEqual(order.Where(one => !one.Steady))))
                foreach (var one in said.Where(one => !one.Steady).ToList())
                {
                    if (order.Contains(one))
                        GodotKeep(making, one, depth);
                    else if (one.Does)
                        Line(depth, GodotDone(one));
                }
            if (twiceAbove && !GodotShort(above.Text))
                GodotKeep(making, above, depth);
            if (twiceSet && !GodotShort(turn.Text))
                GodotKeep(making, turn, depth);
            string keep(string name, string purr, string text)
            {
                if (GodotShort(text))
                    return text;
                name = GodotFresh(line, local + name);
                Line(depth, purr + " " + name + " = " + text + ";");
                return name;
            }

            string over = !(placed || turned) ? null : above.By == "PutBeside" ? TheWorld(at) + ".Parent(" + above.Text + ")"
                : above.By is "PutOwned" or "PutBesideOwner" ? $"Godot.{(above.By == "PutOwned" ? "OwnerOf" : "AboveOwner")}({TheWorld(at)}, {above.Text}{(above.Parts ? ", true" : "")})" : above.Text;
            if (placed && turned)
                over = keep("Parent", "Entity", over);
            var with = new List<string> { scene.Text };
            void add(bool there, string component, IEnumerable<string> sets)
            {
                string set = string.Join(", ", sets.Where(one => one != null));
                if (set != "")
                    with.Add((there ? "" : "ifPresent: ") + component + " { " + set + " }");
            }
            string maybeBody = null;
            foreach (var (of, set) in fields)
                add(making.Root != null && IsUnder(making.Root, of), ComponentName(of), set.Select(one => Word(one.Name) + " = " + one.Value));
            if (body)
            {
                add(HasBody2D(making.Root) || HasBody3D(making.Root), box + ".Body", new[]
                {
                    place == null ? null : "position = " + place.Value, turn == null ? null : (is2D ? "angle = " : "rotation = ") + turn.Value,
                    speed == null || walks != null ? null : "velocity = " + speed.Value, spin == null ? null : (is2D ? "spin = " : "angularVelocity = ") + spin.Value,
                });
                if (walks != null)
                    add(GodotWalks(making.Root) != null, walks, new[] { speed == null ? null : "velocity = " + speed.Value });
            }
            else
            {
                string put = null, turnedTo = null, bodyPut = null, bodyTurned = null;
                if (place != null && flat && !placed)
                {
                    bodyPut = onBody ? keep("Position", "float2", place.Value) : place.Value;
                    put = "Godot.Place(" + bodyPut + ")";
                }
                else if (place != null)
                {
                    put = flat ? "Godot.Place(" + place.Value + ")" : place.Value;
                    if (placed)
                        put = GodotBeside(above, at, "At", GodotPlaceUnder() + "(" + TheWorld(at) + ", " + over + ", " + put + ")");
                    if (onBody)
                        put = keep("Position", "float3", put);
                    bodyPut = flat ? put + ".xy" : put;
                }
                if (turn != null && flat && !turned)
                {
                    bodyTurned = onBody ? keep("Rotation", "float", turn.Text) : turn.Text;
                    turnedTo = turn.As(bodyTurned);
                }
                else if (turn != null)
                {
                    turnedTo = turned ? GodotBeside(above, at, "Turn", (flat ? GodotTurnUnder2D() : GodotTurnUnder()) + "(" + TheWorld(at) + ", " + over + ", " + turn.Value + ")") : turn.Value;
                    if (onBody)
                        turnedTo = keep("Rotation", "quaternion", turnedTo);
                    bodyTurned = flat ? "Godot.Angle(" + turnedTo + ")" : turnedTo;
                }
                add(false, "Transform", new[] { put == null ? null : "localPosition = " + put, turnedTo == null ? null : "localRotation = " + turnedTo });
                int before = with.Count;
                if (onBody)
                    add(false, box + ".Body", new[] { bodyPut == null ? null : "position = " + bodyPut, bodyTurned == null ? null : (flat ? "angle = " : "rotation = ") + bodyTurned });
                if (onBody && !sure)
                {
                    maybeBody = with[before];
                    with.RemoveAt(before);
                }
            }
            if (turn?.Kept != null)
                with.Add("ifPresent: " + turn.Kept(turn.Text));
            if (mode != null)
                with.Add($"Godot.ProcessMode {{ process_mode = {mode.Value} }}");
            if (owner != null)
                with.Add($"Owner {{ player = {owner.Value} }}");
            if (chunk != null)
                with.Add($"Visibility {{ group = {chunk.Value}.group }}");

            named |= above != null || goes != null;
            var kept = making.Local?.Type as INamedTypeSymbol ?? type;
            string name = making.Local == null ? named ? GodotFresh(line, "made") : null : Word(local);
            string start = named ? (making.Local != null ? TypeOf(making.Local, making.Local.Type, at) : IsIdentity(type) ? "Entity<" + ComponentName(type) + ">" : "Entity") + " " + name + " = " : "";
            string whole = named ? GodotAs(kept, making.Root, scene.Text, "\n") : "\n"; // (what goes around the Spawn)
            string open = start + whole.Substring(0, whole.IndexOf('\n')) + "Spawn(" + string.Join(", ", with), close = ")" + whole.Substring(whole.IndexOf('\n') + 1) + ";";
            if (maybeBody == null)
                Line(depth, open + close);
            else
            {
                // (a game with no body of its own may still have the packages of one, by its scenes)
                Line(depth, open);
                Line(0, "#if PACKAGE_" + box.ToUpperInvariant());
                Line(depth + 1, ", " + maybeBody);
                Line(0, "#endif");
                Line(depth + 1, close);
            }
            if (making.Local != null)
                made.Add(making.Local);
            if (above != null)
                GodotPut(above, name, at, depth);
            if (goes != null)
                Line(depth, goes.As(name));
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
            "    return world.Has<Transform>(above) ? Godot.TurnUnder(world.LocalToWorld(above), turn) : turn;\n" +
            "}\n");

        string GodotTurnUnder2D() => Use("GodotTurnUnder2D",
            "// A 2D node's rotation in the world as one put under another has it\n" +
            "quaternion GodotTurnUnder2D(World world, Entity above, quaternion turn)\n" +
            "{\n" +
            "    return world.Has<Transform>(above) ? Godot.TurnUnder(world.LocalToWorld(above), Godot.Angle(turn)) : turn;\n" +
            "}\n");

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

        // The component that says an entity is a node of a type. Null where none does
        string GodotNodeComponent(ITypeSymbol type) => IsIdentity(type) ? ComponentName(type) : !IsGodot(type) ? null : type.Name switch
        {
            "RigidBody3D" or "RigidBody2D" => GodotRigid(type.Name),
            "VehicleBody3D" => "Vehicles.Vehicle",
            "VehicleWheel3D" => "Vehicles.VehicleWheel",
            "CollisionShape3D" or "CollisionShape2D" or "CollisionPolygon2D" when GodotShapesReached() => "Godot.CollisionShape",
            "RayCast3D" or "RayCast2D" => "Godot.RayCast",
            GodotObstacle or GodotRegion or GodotLink => GodotGroundComponent(type),
            GodotLayer => "Godot.TileMapLayer",
            "CharacterBody3D" => "Godot.Character3D",
            "CharacterBody2D" => "Godot.Character2D",
            _ => null,
        };

        string GodotNodeTypeTest(ExpressionSyntax at, ExpressionSyntax value, ITypeSymbol targetType, ILocalSymbol named = null)
        {
            if (targetType == null) return null;
            string component = GodotNodeComponent(targetType);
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
            // A push that isn't central is where the body is if no place is given
            bool placed = method.Name is "ApplyImpulse" or "ApplyForce";
            string push = Given(0), at = !placed ? null : Given(1) ?? (is2d ? "float2(0, 0)" : "float3(0, 0, 0)");
            string dt = (code?.TimeName ?? "time") + ".dt";
            // A force is a tick's worth of it, at once, which the step's damping leaves whole. It takes its share of an impulse
            bool force = method.Name is "ApplyCentralForce" or "ApplyForce" or "ApplyTorque";
            if (force) push = "(" + push + ") * " + dt;
            if (self)
                return at != null ? "Godot." + (force ? "PushAt" : "ImpulseAt") + "(" + (is2d ? code.Physics2DName : code.PhysicsName) + ", " + BodyHere + ", " + push + ", " + at + (force ? "" : ", " + dt) + ")"
                    : BodyHere + "." + (!turns ? "impulse" : is2d ? "turn" : "angularImpulse") + " += " + (force ? push : "(" + push + ") * " + GodotKept(turns, dt, BodyHere));
            if (ParallelEditRefused(call, is2d ? "Box2D.Body" : "Box3D.Body"))
                return "";
            string helper = at != null ? GodotPushOtherAt(is2d, force) : GodotPushOther(is2d, turns, force);
            return helper + "(" + (at != null ? (is2d ? code.Physics2DName : code.PhysicsName) + ", " : "") + TheWorld(call) + ", " + EntityText(receiver) + ", " + push + (at != null ? ", " + at : "") + (force ? "" : ", " + dt) + ")";
        }

        // What Godot's damping leaves of an impulse given to `body` (packages/godot)
        static string GodotKept(bool turns, string dt, string body = "body") => "Godot.Kept(" + body + "." + (turns ? "angularDamping" : "linearDamping") + ", " + dt + ")";

        string GodotPushOtherAt(bool is2d, bool force)
        {
            string d = is2d ? "2" : "3", name = "Godot" + (force ? "Push" : "Impulse") + "OtherAt" + d + "D";
            return Use(name,
                $"// Godot's {(force ? "ApplyForce (a tick's worth)" : "ApplyImpulse")} of another entity's body\n" +
                $"void {name}(Box{d}D.Physics physics, mut World world, Entity other, float{d} push, float{d} at{(force ? "" : ", float dt")})\n" +
                $"{{\n    world.Edit<Box{d}D.Body>(other, body) {{ Godot.{(force ? "PushAt(physics, body, push, at)" : "ImpulseAt(physics, body, push, at, dt)")}; }}\n}}\n");
        }

        string GodotPushOther(bool is2d, bool turns, bool force)
        {
            string d = is2d ? "2" : "3", what = turns ? "Torque" : "Central", kind = turns && force ? "" : force ? "Force" : "Impulse";
            string name = "Godot" + (turns ? "Turn" : "Push") + (force ? "" : "Impulse") + "Other" + d + "D";
            return Use(name,
                $"// Godot's Apply{what}{kind}{(force ? " (a tick's worth)" : "")} of another entity's body\n" +
                $"void {name}(mut World world, Entity other, {(turns && is2d ? "float" : "float" + d)} push{(force ? "" : ", float dt")})\n" +
                $"{{\n    world.Edit<Box{d}D.Body>(other, body) {{ body.{(!turns ? "impulse" : is2d ? "turn" : "angularImpulse")} += push{(force ? "" : " * " + GodotKept(turns, "dt"))}; }}\n}}\n");
        }

        // A statement GodotWritten writes its own way, in an Edit or as several lines (or with one that lets a node's angles go:
        // Lowerer.Godot.Angles.cs): another node's place, turn or velocity set, a layer or a mask set, and a query's setting or its count (Lowerer.Godot.Queries.cs). Alone
        // after an `if` or a `foreach`, it is a block there.
        bool GodotWrites(StatementSyntax statement)
        {
            if (!IsGodotHost || code == null)
                return false;
            if (AnglesLetGo(statement, true).Count > 0)
                return true;
            if (!(statement is ExpressionStatementSyntax es))
                return false;
            if (GodotBeltStep(es.Expression, model) != null)
                return true;
            if (es.Expression is InvocationExpressionSyntax call)
                return model.GetSymbolInfo(call).Symbol is IMethodSymbol m && IsGodot(m.ContainingType)
                    && (m.Name is "SetCollisionLayerValue" or "SetCollisionMaskValue" || IsGodotMonitoringDeferred(call, m, model));
            if (GodotGroundStep(es.Expression) != null)
                return true;
            if (!(es.Expression is AssignmentExpressionSyntax set))
                return false;
            if (GodotSetsQuery(set) || GodotOverlapCounted(set.Right) != null)
                return true;
            var written = model.GetSymbolInfo(Strip(set.Left)).Symbol;
            if (written is IFieldSymbol { Name: "Rewind" } && IsGodotNodeBase(written.ContainingType))
                return Strip(set.Left) is MemberAccessExpressionSyntax body && !SelfEntity(body.Expression, code);
            if (!(written is IPropertySymbol p) || !IsGodot(p.ContainingType))
                return false;
            return p.Name is "CollisionLayer" or "CollisionMask" or "Monitoring" || IsGodotProcessMode(p) || IsGodotRay(p.ContainingType) || IsGodotGround(p.ContainingType) || IsGodotLayer(p.ContainingType)
                || (p.Name is "Position" or "GlobalPosition" or "Quaternion" or "LinearVelocity" or "AngularVelocity" or "Velocity" || IsAngles(p.Name))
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
                Line(depth, $"{LayersHere}.{field} = {value(LayersHere + "." + field)};");
                // A body physics doesn't move has no mask in its filter: Godot's holds nothing up
                string asked = kind is "Kinematic2D" or "Kinematic3D" or "Character2D" or "Character3D" or "Static2D" or "Static3D" ? "0" : kind is "Area2D" or "Area3D" ? "Godot.Hears(" + LayersHere + ")" : LayersHere + ".mask";
                Line(depth, $"Godot.SetFilter({FilterHere}, {LayersHere}.layer, {asked}, {(kind is "Area2D" or "Area3D" ? "true" : "false")});");
                if (!isLayer && kind is "Character2D" or "Character3D") Line(depth, $"{CharacterHere}.meets = {LayersHere}.mask;");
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

        // A property whose uint is the bits of layers: a body's, an agent's, an obstacle's, a region's or a link's
        static bool IsGodotLayers(ISymbol symbol) => symbol is IPropertySymbol layers
            && (layers.Name is "CollisionLayer" or "CollisionMask" && IsGodot(layers.ContainingType) || layers.Name is "NavigationLayers" or "AvoidanceLayers" or "AvoidanceMask" && (IsAgent(layers.ContainingType) || IsGodotGround(layers.ContainingType) || IsGodotObstacleValue(layers.ContainingType) || IsGodotLinkValue(layers.ContainingType)));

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
            if (ChainValue(value) is string kept)
                return kept;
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

            if (GodotMonitoringWritten(e, at, depth) || GodotBeltWritten(e, at, depth) || GodotGroundStepped(e, at, depth)) return true;
            if (!(e is AssignmentExpressionSyntax assign)) return GodotAnglesStepped(e, at, depth);
            if (GodotProcessWritten(assign, at, depth) || GodotRayWritten(assign, at, depth) || GodotGroundWritten(assign, at, depth) || GodotTileWritten(assign, at, depth)) return true;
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
                && (assignLeftSym.Name is "Position" or "GlobalPosition" or "Quaternion" or "LinearVelocity" or "AngularVelocity" or "Velocity" || IsAngles(assignLeftSym.Name))
                && Strip(assign.Left) is MemberAccessExpressionSyntax otherMa
                && !SelfEntity(otherMa.Expression, code) && !IsGodotWheel(model.GetTypeInfo(otherMa.Expression).Type) && !IsGodotShape(model.GetTypeInfo(otherMa.Expression).Type))
            {
                var rtype = model.GetTypeInfo(Strip(otherMa.Expression)).Type;
                if ((IsIdentity(rtype) || IsGodotEntityNode(rtype)) && AnglesOf(otherMa, model) is IPropertySymbol its && GodotAnglesWritten(assign, its, otherMa.Expression, at, depth))
                    return true;
                if (IsIdentity(rtype) || IsGodotEntityNode(rtype))
                {
                    bool b3 = HasBody3D(rtype), b2 = HasBody2D(rtype);
                    string comp = null, field = null;
                    // Its angles, in the world too: a body's are the one rotation it has; any other node's are worked out
                    // under what is above it, so they are set whole
                    bool angles = IsAngles(assignLeftSym.Name) && !b2, under = angles && AnglesInWorld(assignLeftSym.Name) && !b3;
                    switch (assignLeftSym.Name)
                    {
                        case "Position":
                        case "GlobalPosition":
                            comp = b3 ? "Box3D.Body" : b2 ? "Box2D.Body" : "Transform";
                            field = (b3 || b2 || assignLeftSym.Name == "GlobalPosition") ? "position" : "localPosition";
                            break;
                        case "Rotation":
                        case "RotationDegrees":
                        case "GlobalRotation":
                        case "GlobalRotationDegrees":
                            // A number in 2D; in 3D Godot's angles, which make its rotation whole
                            if (b2) { comp = "Box2D.Body"; field = "angle"; }
                            else if (under && !assign.IsKind(SyntaxKind.SimpleAssignmentExpression) || !(assign.OperatorToken.Text is "=" or "+=" or "-=" or "*=" or "/="))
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
                        bool plain = plainParents != null && comp == "Transform" && field != "position" && !under;
                        if (plain && GodotDoes(otherMa.Expression)) // (asked for once: the calls below name it more than that)
                        {
                            string moved = FormLocal(otherMa.Expression, "moved");
                            From(at);
                            Line(depth, "var " + moved + " = " + ent + ";");
                            ent = moved;
                        }
                        string rhs = GodotEditValue(assign.Right, comp, ent, ev);
                        string op = assign.OperatorToken.Text;
                        string now = plain ? GodotPlainRead(TheWorld(assign), ent, ev, field) : ev + "." + field;
                        if (angles && op != "=") // The angles it has, with these on them
                        {
                            rhs = (b3 || plain ? GodotAngles(assignLeftSym.Name, now, false, IsGodotFlat(rtype), null) : GodotEditValue(assign.Left, comp, ent, ev)) + " " + op.TrimEnd('=') + " (" + rhs + ")";
                            op = "=";
                        }
                        if (op is "=" or "+=" or "-=")
                            rhs = GodotRadians(assignLeftSym.Name, rhs);
                        if (under)
                        {
                            string above = TheWorld(assign) + ".ParentToWorld(" + ent + ")";
                            rhs = "Godot.TurnUnder(" + above + ", " + (IsGodotFlat(rtype) ? rhs : "quaternion.Euler(" + rhs + ")") + ")";
                        }
                        else if (angles)
                            rhs = (IsGodotFlat(rtype) ? "Godot.Turn" : "quaternion.Euler") + "(" + rhs + ")";
                        if (comp == "Transform" && field is "position" or "localPosition" && IsGodotFlat(rtype))
                        {
                            if (op != "=")
                                rhs = $"{now}.xy {op.TrimEnd('=')} ({rhs})";
                            rhs = $"Godot.Place({rhs})";
                            op = "=";
                        }
                        From(at);
                        if (plain)
                        {
                            if (op != "=")
                                rhs = $"{now} {op.TrimEnd('=')} ({rhs})";
                            Line(depth, $"{TheWorld(assign)}.Edit<{comp}>({ent}, {ev}) {{ {GodotPlainPut(TheWorld(assign), ent, ev, field, rhs)}; }}");
                            return true;
                        }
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
