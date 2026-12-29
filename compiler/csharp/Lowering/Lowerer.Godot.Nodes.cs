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

        // What a line after `var node = Scene.Instantiate<T>();` gives the node: the member it sets, or the call that gives
        // it an owner or a chunk, or adds it (`attaches`). null for a line that is none of these. The lines right after it's
        // added are part of it too, as Godot's code writes them (`AddChild(node); node.GlobalPosition = at;`): it's made at
        // the end of the tick, with what they say.
        static ExpressionSyntax GodotSpawnPart(StatementSyntax line, ILocalSymbol local, CachedModel m, out bool attaches)
        {
            attaches = false;
            bool names(ExpressionSyntax e) => e != null && Same(m.GetSymbolInfo(Strip(e)).Symbol, local);
            var said = (line as ExpressionStatementSyntax)?.Expression;
            if (said is AssignmentExpressionSyntax assign && assign.IsKind(SyntaxKind.SimpleAssignmentExpression)
                && Strip(assign.Left) is MemberAccessExpressionSyntax set && names(set.Expression))
                return assign.Left;
            if (!(said is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol method))
                return null;
            var arguments = call.ArgumentList.Arguments;
            if (method.Name == "GiveOwnership" && arguments.Count == 1 && names(ReceiverOf(call))
                || method.Name == "Attach" && IsChunksType(method.ContainingType) && arguments.Count == 2 && names(arguments[0].Expression))
                return call;
            attaches = method.Name is "AddSibling" or "AddChild" && IsGodot(method.ContainingType) && arguments.Count >= 1 && names(arguments[0].Expression);
            return attaches ? call : null;
        }

        // Whether a node made in this method may be in the match by `at`: the method waited since, for a tick or more
        static bool GodotWaited(ILocalSymbol local, SyntaxNode at) =>
            local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is SyntaxNode made
            && at.Ancestors().OfType<BaseMethodDeclarationSyntax>().FirstOrDefault() is SyntaxNode method
            && method.DescendantNodes().OfType<AwaitExpressionSyntax>().Any(wait => wait.SpanStart > made.SpanStart && (wait.Span.End <= at.SpanStart || InLoopWith(wait, at, made)));

        // ...or waits in a loop around the line, which comes again after it
        static bool InLoopWith(SyntaxNode wait, SyntaxNode at, SyntaxNode made) =>
            at.Ancestors().Any(n => n is ForStatementSyntax or ForEachStatementSyntax or WhileStatementSyntax or DoStatementSyntax && n.Span.Contains(wait.Span) && !n.Span.Contains(made.Span));

        // The class whose field `node.Field` reads, of a node this method added in this tick: what it's made with has it,
        // and the match doesn't yet. null for anything else
        INamedTypeSymbol GodotMadeRead(MemberAccessExpressionSyntax read, ILocalSymbol local, CachedModel m)
        {
            if (!(Strip(read.Expression) is IdentifierNameSyntax id && id.Identifier.ValueText == local.Name && Same(m.GetSymbolInfo(id).Symbol, local)))
                return null;
            var field = m.GetSymbolInfo(read).Symbol;
            if (!(field is IFieldSymbol { IsStatic: false } || field is IPropertySymbol { IsStatic: false } property && IsAutoProperty(property)) || !IsIdentity(field.ContainingType)
                || FieldKind(field) != "state" || IsWritten(read) || read.Parent is MemberAccessExpressionSyntax or ElementAccessExpressionSyntax && IsChanged(read) || GodotWaited(local, read))
                return null;
            return field.ContainingType;
        }

        // The component a node added in this tick is made with, by the node's local and the class (GodotSpawnStatements)
        readonly Dictionary<ISymbol, Dictionary<INamedTypeSymbol, string>> godotMadeWith = new Dictionary<ISymbol, Dictionary<INamedTypeSymbol, string>>(SymbolEqualityComparer.Default);

        // `node.Field` of a node added in this tick, from what it's made with. null for any other
        string GodotMadeField(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            if (godotMadeWith.Count == 0 || !(model.GetSymbolInfo(Strip(m.Expression)).Symbol is ILocalSymbol local) || !godotMadeWith.TryGetValue(local, out var with)
                || !(GodotMadeRead(m, local, model) is INamedTypeSymbol of) || !with.TryGetValue(of, out string name))
                return null;
            return IdentityField(m, symbol, name);
        }

        // `node.GetNode<T>("Path")` of a node this method made in this tick: what's under it comes with it. null for any other
        ILocalSymbol GodotMadeChild(InvocationExpressionSyntax call) =>
            model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "GetNode" or "GetNodeOrNull" } method && IsGodot(method.ContainingType)
            && ReceiverOf(call) is ExpressionSyntax receiver && model.GetSymbolInfo(Strip(receiver)).Symbol is ILocalSymbol local && !GodotWaited(local, call)
            && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax { Parent.Parent: LocalDeclarationStatementSyntax decl } && IsGodotInstantiateDecl(decl, model)
                ? local : null;

        readonly HashSet<SyntaxNode> godotChildrenTold = new HashSet<SyntaxNode>(); // (each said once, by whichever reads it first)

        string GodotMadeChildRefused(InvocationExpressionSyntax call, ILocalSymbol local) => !godotChildrenTold.Add(call) ? "default"
            : RefuseAt(call, "PCS0524", $"`{local.Name}` and the nodes under it are in the match from the end of the tick, so `{Short(call.Expression)}` can't be used here yet. Set a field of `{local.Name}`'s own before you add it (`{local.Name}.Goal = ...;`), and use it in its own `[On<Events.EarlySpawned>] void OnEarlySpawned()`.");

        // Says what a method does with a node it added in this tick that can't be done yet: the match has it from the
        // tick's end. What is given to it then is fine: a component, an owner, a parent, its end
        void GodotMadeUses(IEnumerable<StatementSyntax> after, ILocalSymbol local, string attach)
        {
            foreach (var id in after.SelectMany(s => s.DescendantNodesAndSelf()).OfType<IdentifierNameSyntax>())
            {
                if (id.Identifier.ValueText != local.Name || !Same(model.GetSymbolInfo(id).Symbol, local) || GodotWaited(local, id))
                    continue;
                if (!(id.Parent is MemberAccessExpressionSyntax asked && asked.Expression == id && model.GetSymbolInfo(asked).Symbol is ISymbol member)
                    || !IsGodot(member.ContainingType) && !IsGodotNodeBase(member.ContainingType)
                    || member.Name is "QueueFree" or "Reparent" or "AddChild" or "Entity"
                    || ApiOf(member as IMethodSymbol) is Api.AddComponent or Api.AddComponentValue or Api.RemoveComponent or Api.GiveOwnership or Api.RemoveOwnership)
                    continue;
                if (asked.Parent is InvocationExpressionSyntax child && GodotMadeChild(child) != null)
                    GodotMadeChildRefused(child, local);
                else
                    RefuseAt(asked, "PCS0524", $"`{local.Name}` is in the match from the end of the tick, so `{Short(asked)}` can't be used here yet. Set it up before `{attach}({local.Name});` or on the lines right after that, and do the rest in its own `[On<Events.EarlySpawned>] void OnEarlySpawned()`.");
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
                    bool attached = false;
                    int end = i + 1;
                    for (int j = i + 1; j < stmts.Count; j++)
                    {
                        if (stmts[j] is LocalDeclarationStatementSyntax interDecl
                            && !IsGodotInstantiateDecl(interDecl, m)
                            && !ReferencesLocal(interDecl, local, m))
                        {
                            continue;
                        }
                        if (GodotSpawnPart(stmts[j], local, m, out bool attaches) is not ExpressionSyntax part || attaches && attached)
                            break;
                        f.SetInSpawn.Add(part);
                        attached |= attaches;
                        end = j + 1;
                        // Where it is in the world, once it's under another node (GodotSpawnStatements)
                        if (attached && part is MemberAccessExpressionSyntax { Name: { Identifier: { ValueText: "GlobalPosition" or "GlobalRotation" } } } && !IsGodotBodyNode(local.Type))
                            f.World = Max(f.World, Access.Read);
                    }
                    // What it was made with, read back
                    for (int j = end; attached && j < stmts.Count; j++)
                        foreach (var read in stmts[j].DescendantNodesAndSelf().OfType<MemberAccessExpressionSyntax>())
                            if (GodotMadeRead(read, local, m) != null)
                                f.SetInSpawn.Add(read);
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
                    f.Entity = true;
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
                || GodotLearnRay(f, node, symbol, receiver))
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
                || GodotLearnRayCall(f, method, receiver, call))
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
                    if (GodotRayMember(m, symbol, ent) is string its)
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
            // Valid spawns are consumed as a block by GodotSpawnStatements before expression lowering.
            if (method.Name == "Instantiate" && IsGodotPackedScene(owner))
                return RefuseAt(call, "PGC0003", GodotSpawnAdvice);
            var receiver = ReceiverOf(call);
            bool self = code != null && SelfEntity(receiver, code);

            if (GodotMadeChild(call) is ILocalSymbol made)
                return GodotMadeChildRefused(call, made);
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
            if (receiver != null && code != null && GodotRayCall(call, method, receiver) is string asked)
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

        // ---- PackedScene.Instantiate<T>() + property assignments + AddSibling/AddChild ----
        const string GodotSpawnAdvice = "Use the spawning node's exported PackedScene field directly. In each branch, declare a new local with `var node = Scene.Instantiate<T>();`, set its properties, then call `AddSibling(node);` or `AddChild(node);` in that block.";

        int GodotSpawnLastTouch(IReadOnlyList<StatementSyntax> statements, int index, ILocalSymbol local, out StatementSyntax interruption)
        {
            // Pre-scan to find the last statement belonging to this spawn (properties, GiveOwnership, Chunks.Attach, AddChild/AddSibling),
            // allowing intervening plain local declarations (e.g. `float angle = ...;`) that don't reference `local`.
            interruption = null;
            int lastTouch = index;
            bool attached = false;
            for (int j = index + 1; j < statements.Count; j++)
            {
                if (statements[j] is LocalDeclarationStatementSyntax interDecl
                    && !IsGodotInstantiateDecl(interDecl, model)
                    && !ReferencesLocal(interDecl, local, model))
                {
                    continue;
                }
                if (GodotSpawnPart(statements[j], local, model, out bool attaches) != null && !(attaches && attached))
                {
                    lastTouch = j;
                    attached |= attaches;
                    continue;
                }
                interruption = attached ? null : statements[j];
                break;
            }
            return lastTouch;
        }

        // The lines of a block, or of a `case`
        static SyntaxList<StatementSyntax> StatementsIn(SyntaxNode at) =>
            at is BlockSyntax block ? block.Statements : at is SwitchSectionSyntax section ? section.Statements : default;

        // Only reached for an attachment the spawn scan couldn't consume. Use the same scan for its first interruption.
        string GodotUnfinishedSpawn(InvocationExpressionSyntax attach, string name)
        {
            if (attach.Parent?.Parent is (BlockSyntax or SwitchSectionSyntax) and var block && attach.ArgumentList.Arguments.Count > 0
                && model.GetSymbolInfo(Strip(attach.ArgumentList.Arguments[0].Expression)).Symbol is ILocalSymbol local
                && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax variable
                && variable.Parent?.Parent is LocalDeclarationStatementSyntax decl && decl.Parent == block
                && decl.Declaration.Variables.Count == 1 && IsGodotInstantiateDecl(decl, model))
            {
                GodotSpawnLastTouch(StatementsIn(block), StatementsIn(block).IndexOf(decl), local, out var interruption);
                if (interruption is ExpressionStatementSyntax statement && statement.SpanStart < attach.SpanStart)
                {
                    if (statement.DescendantNodes().OfType<InvocationExpressionSyntax>().Any(asked => GodotMadeChild(asked) != null))
                        return "default"; // (told on that line)
                    if (statement.Expression is InvocationExpressionSyntax call && call.Expression is MemberAccessExpressionSyntax member
                        && Same(model.GetSymbolInfo(Strip(member.Expression)).Symbol, local)
                        && model.GetSymbolInfo(call).Symbol is IMethodSymbol method && ApiOf(method) != Api.GiveOwnership)
                        return Refused(call, $"`{local.Name}.{method.Name}` interrupts the spawn between `Instantiate<T>()` and `{name}({local.Name})`. Set fields on the new node and call `{method.Name}` in its own [On<Events.EarlySpawned>] method.");
                    if (!ReferencesLocal(statement, local, model))
                        return Refused(statement.Expression, $"`{Short(statement.Expression)}` interrupts the spawn. Move this statement before `Instantiate<T>()`, then set up `{local.Name}` and call `{name}({local.Name});`.");
                }
            }
            return Refused(attach, $"`{name}` must finish a spawn in the same block as `var node = scene.Instantiate<T>();`. Move branches before `Instantiate<T>()`, set the node's properties, then call `{name}(node);`.");
        }

        // Matches a local variable initialized by `sceneField.Instantiate<T>()` (or `sceneField.Instantiate() as T`),
        // followed by field/Position/Quaternion/GiveOwnership statements and an `AddSibling(v)` / `AddChild(v)`.
        int GodotSpawnStatements(IReadOnlyList<StatementSyntax> statements, int index, int depth)
        {
            if (!IsGodotHost || code == null) return 0;
            if (!(statements[index] is LocalDeclarationStatementSyntax decl) || decl.Declaration.Variables.Count != 1)
                return 0;
            var variable = decl.Declaration.Variables[0];
            if (variable.Initializer == null) return 0;
            var init = Strip(variable.Initializer.Value);
            INamedTypeSymbol spawnedType = null;
            InvocationExpressionSyntax instCall = null;
            if (init is InvocationExpressionSyntax ic && model.GetSymbolInfo(ic).Symbol is IMethodSymbol im
                && IsGodotPackedScene(im.ContainingType) && im.Name == "Instantiate")
            {
                instCall = ic;
                spawnedType = (im.TypeArguments.Length == 1 ? im.TypeArguments[0] : model.GetTypeInfo(init).Type) as INamedTypeSymbol;
            }
            else if (init is BinaryExpressionSyntax asExpr && asExpr.IsKind(SyntaxKind.AsExpression)
                && Strip(asExpr.Left) is InvocationExpressionSyntax aic && model.GetSymbolInfo(aic).Symbol is IMethodSymbol aim
                && IsGodotPackedScene(aim.ContainingType) && aim.Name == "Instantiate")
            {
                instCall = aic;
                spawnedType = model.GetTypeInfo(asExpr).Type as INamedTypeSymbol;
            }
            if (instCall == null || spawnedType == null || !IsIdentity(spawnedType))
                return 0;

            var local = model.GetDeclaredSymbol(variable) as ILocalSymbol;
            if (local == null) return 0;

            int lastTouch = GodotSpawnLastTouch(statements, index, local, out _);

            // The bake resolves exported names, not an expression selecting a node at run time.
            var scene = ReceiverOf(instCall);
            if (Strip(scene) is ConditionalExpressionSyntax)
            {
                RefuseAt(scene, "PGC0003", GodotSpawnAdvice);
                return lastTouch - index + 1;
            }
            if (Strip(scene) is MemberAccessExpressionSyntax access && !(Strip(access.Expression) is ThisExpressionSyntax)
                && model.GetSymbolInfo(access).Symbol is { IsStatic: false })
            {
                RefuseAt(access, "PGC0003", $"`{access}` reads a PackedScene through another node. Put `[Export] public PackedScene {access.Name};` on the spawning node, assign the .tscn in the Inspector and call `{access.Name}.Instantiate<{spawnedType.Name}>()` here.");
                return lastTouch - index + 1;
            }
            string sceneKey = scene?.ToString() ?? spawnedType.Name;
            int sceneId = GodotSceneIndex(sceneKey);
            var chain = Lineage(spawnedType).Reverse().ToList();
            var fieldsByComp = new Dictionary<INamedTypeSymbol, List<string>>(SymbolEqualityComparer.Default);
            foreach (var c in chain)
                fieldsByComp[c] = new List<string>();
            string spawnParent = null, attachedBy = null;
            bool worldPosition = false, worldRotation = false;   // set as the world has it, once it was added
            string posExpr = null, rotExpr = null, speedExpr = null, spinExpr = null, ownerExpr = null, chunkExpr = null, modeExpr = null;
            var pendingValues = new Dictionary<string, string>(StringComparer.Ordinal);
            string SpawnValue(ExpressionSyntax value)
            {
                if (ReferencesLocal(value, local, model))
                    return RefuseAt(value, "PGC0003", $"`{local.Name}` isn't in the match yet. Compute the value in a local before Instantiate, then use that local instead of reading `{local.Name}` before AddSibling or AddChild.");
                return Expression(value);
            }
            int consumed = lastTouch - index + 1;
            for (int j = index + 1; j <= lastTouch; j++)
            {
                if (statements[j] is LocalDeclarationStatementSyntax interDecl)
                {
                    Statement(interDecl, depth);
                    continue;
                }
                if (statements[j] is ExpressionStatementSyntax es)
                {
                    if (es.Expression is AssignmentExpressionSyntax assign && assign.IsKind(SyntaxKind.SimpleAssignmentExpression)
                        && Strip(assign.Left) is MemberAccessExpressionSyntax ma
                        && Same(model.GetSymbolInfo(Strip(ma.Expression)).Symbol, local))
                    {
                        string memberName = ma.Name.Identifier.ValueText;
                        string rhs;
                        if (Strip(assign.Right) is MemberAccessExpressionSyntax rhsMa
                            && Same(model.GetSymbolInfo(Strip(rhsMa.Expression)).Symbol, local)
                            && pendingValues.TryGetValue(rhsMa.Name.Identifier.ValueText, out var prevVal))
                        {
                            rhs = prevVal;
                        }
                        else
                        {
                            rhs = SpawnValue(assign.Right);
                        }
                        pendingValues[memberName] = rhs;
                        if (memberName is "Position" or "GlobalPosition") worldPosition = attachedBy != null && memberName == "GlobalPosition";
                        else if (memberName is "Quaternion" or "Rotation" or "GlobalRotation") worldRotation = attachedBy != null && memberName == "GlobalRotation";
                        if (memberName is "Position" or "GlobalPosition") posExpr = rhs;
                        else if (memberName == "Quaternion") rotExpr = rhs;
                        else if (memberName is "Rotation" or "GlobalRotation" && model.GetSymbolInfo(ma).Symbol is IPropertySymbol turn && IsGodot(turn.ContainingType))
                            rotExpr = IsGodot2DBody(spawnedType) ? rhs : (IsGodotFlat(spawnedType) ? "Godot.Turn" : "quaternion.Euler") + "(" + rhs + ")";
                        else if (IsGodotProcessMode(model.GetSymbolInfo(ma).Symbol)) modeExpr = rhs;
                        else if (memberName == "LinearVelocity") speedExpr = rhs;
                        else if (memberName == "AngularVelocity") spinExpr = rhs;
                        else if (memberName == "Velocity" && GodotBodyKind(spawnedType) is "Character3D" or "Character2D") speedExpr = rhs;
                        else
                        {
                            var declOwner = model.GetSymbolInfo(ma).Symbol?.ContainingType as INamedTypeSymbol;
                            if (IsGodot(declOwner))
                            {
                                RefuseAt(ma, "PGC0003", $"`{memberName}` can't be set on a node code makes. Set it on the scene's root in the Inspector, or set one of its place, its rotation, its velocity or your own fields here.");
                                continue;
                            }
                            var targetComp = declOwner != null && fieldsByComp.ContainsKey(declOwner) ? declOwner : spawnedType;
                            fieldsByComp[targetComp].RemoveAll(s => s.StartsWith(memberName + " = ", StringComparison.Ordinal));   // (the last wins)
                            fieldsByComp[targetComp].Add(memberName + " = " + rhs);
                        }
                        continue;
                    }
                    if (es.Expression is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol cm)
                    {
                        if (cm.Name == "GiveOwnership" && call.ArgumentList.Arguments.Count == 1
                            && Same(model.GetSymbolInfo(Strip(ReceiverOf(call))).Symbol, local))
                        {
                            ownerExpr = SpawnValue(call.ArgumentList.Arguments[0].Expression);
                            continue;
                        }
                        if (IsChunksType(cm.ContainingType) && cm.Name == "Attach"
                            && call.ArgumentList.Arguments.Count == 2
                            && Same(model.GetSymbolInfo(Strip(call.ArgumentList.Arguments[0].Expression)).Symbol, local))
                        {
                            chunkExpr = SpawnValue(call.ArgumentList.Arguments[1].Expression);
                            continue;
                        }
                        if (IsGodot(cm.ContainingType) && (cm.Name == "AddSibling" || cm.Name == "AddChild")
                            && call.ArgumentList.Arguments.Count >= 1
                            && Same(model.GetSymbolInfo(Strip(call.ArgumentList.Arguments[0].Expression)).Symbol, local))
                        {
                            spawnParent = GodotAddedUnder(call, cm, spawnedType);
                            attachedBy = cm.Name;
                            continue;
                        }
                    }
                }
            }

            From(statements[index]);
            var after = statements.Skip(index + consumed).ToList();
            var read = new HashSet<INamedTypeSymbol>(SymbolEqualityComparer.Default);
            if (attachedBy != null)
            {
                read.UnionWith(after.SelectMany(s => s.DescendantNodesAndSelf()).OfType<MemberAccessExpressionSyntax>().Select(m => GodotMadeRead(m, local, model)).Where(c => c != null));
                GodotMadeUses(after, local, attachedBy);
                made.Add(local);
            }
            var comps = new List<string>();
            var with = new Dictionary<INamedTypeSymbol, string>(SymbolEqualityComparer.Default);
            foreach (var c in chain)
            {
                string compName = ComponentName(c);
                var cf = fieldsByComp[c];
                // What the Inspector sets on the scene's root, which the addon's bake knows, and over it what the code sets
                if (c.GetMembers().Any(m => m is IFieldSymbol or IPropertySymbol && m.GetAttributes().Any(a => a.AttributeClass?.Name == "ExportAttribute") && FieldKind(m) == "state"))
                {
                    string inScene = GodotSceneValues(sceneId, Qualified(c)) + "()";
                    if (cf.Count > 0 || read.Contains(c))
                    {
                        string named = FreshName(statements[index], local.Name + compName.Replace(".", "_"));
                        Line(depth, (cf.Count > 0 ? "mut " : "") + compName + " " + named + " = " + inScene + ";");
                        foreach (string set in cf)
                            Line(depth, named + "." + set + ";");
                        with[c] = inScene = named;
                    }
                    comps.Add(inScene);
                    continue;
                }
                string values = cf.Count == 0 ? compName : compName + " { " + string.Join(", ", cf) + " }";
                if (read.Contains(c))
                {
                    with[c] = FreshName(statements[index], local.Name + compName.Replace(".", "_"));
                    Line(depth, compName + " " + with[c] + " = " + (cf.Count == 0 ? compName + " { }" : values) + ";");
                    values = with[c];
                }
                comps.Add(values);
            }
            if (with.Count > 0)
                godotMadeWith[local] = with;
            // The scene supplies each omitted member independently, even when code explicitly sets the other to zero.
            bool flat = IsGodotFlat(spawnedType);
            bool is2D = flat || IsGodot2DBody(spawnedType);
            posExpr ??= GodotScenePose(sceneId, "position", is2D ? "float2" : "float3");
            if (rotExpr == null)
            {
                rotExpr = GodotScenePose(sceneId, "rotation", is2D ? "float" : "quaternion");
                if (flat) rotExpr = "Godot.Turn(" + rotExpr + ")";
            }
            string kind = GodotBodyKind(spawnedType);
            if (kind is "Dynamic3D" or "Static3D" or "Kinematic3D" or "Character3D" or "Area3D")
            {
                var bodyParts = new List<string>();
                if (kind == "Static3D") bodyParts.Add("type = Box3D.BodyType.Static");
                bodyParts.Add("position = " + posExpr);
                bodyParts.Add("rotation = " + rotExpr);
                if (speedExpr != null && kind != "Character3D") bodyParts.Add("velocity = " + speedExpr);
                if (spinExpr != null) bodyParts.Add("angularVelocity = " + spinExpr);
                comps.Add("Box3D.Body { " + string.Join(", ", bodyParts) + " }");
                if (IsGodotCar(spawnedType)) comps.Add("Vehicles.Vehicle");
                if (kind == "Character3D")
                    comps.Add(speedExpr == null ? "Godot.Character3D" : "Godot.Character3D { velocity = " + speedExpr + " }");
            }
            else if (kind is "Dynamic2D" or "Static2D" or "Kinematic2D" or "Character2D" or "Area2D")
            {
                var bodyParts = new List<string>();
                if (kind == "Static2D") bodyParts.Add("type = Box2D.BodyType.Static");
                bodyParts.Add("position = " + posExpr);
                bodyParts.Add("angle = " + rotExpr);
                if (speedExpr != null && kind != "Character2D") bodyParts.Add("velocity = " + speedExpr);
                if (spinExpr != null) bodyParts.Add("spin = " + spinExpr);
                comps.Add("Box2D.Body { " + string.Join(", ", bodyParts) + " }");
                if (kind == "Character2D")
                    comps.Add(speedExpr == null ? "Godot.Character2D" : "Godot.Character2D { velocity = " + speedExpr + " }");
            }
            else
            {
                if (flat) posExpr = "Godot.Place(" + posExpr + ")";
                if (spawnParent != null && worldPosition)
                    posExpr = GodotPlaceUnder() + "(" + TheWorld(statements[index]) + ", " + spawnParent + ", " + posExpr + ")";
                if (spawnParent != null && worldRotation)
                    rotExpr = (flat ? GodotTurnUnder2D() : GodotTurnUnder()) + "(" + TheWorld(statements[index]) + ", " + spawnParent + ", " + rotExpr + ")";
                comps.Add($"Transform {{ localPosition = {posExpr}, localRotation = {rotExpr} }}");
            }
            comps.Add($"GodotScene {{ scene = {sceneId} }}");
            if (spawnParent != null)
            {
                godotAddsUnder = true;
                comps.Add($"GodotUnder {{ node = {spawnParent} }}");
            }
            if (modeExpr != null)
                comps.Add($"Godot.ProcessMode {{ process_mode = {modeExpr} }}");
            if (ownerExpr != null)
                comps.Add($"Owner {{ player = {ownerExpr} }}");
            if (chunkExpr != null)
                comps.Add($"Visibility {{ group = {chunkExpr}.group }}");

            bool usedAfter = false;
            for (int k = index + consumed; k < statements.Count && !usedAfter; k++)
            {
                foreach (var id in statements[k].Under<IdentifierNameSyntax>())
                {
                    if (id.Identifier.ValueText == local.Name && Same(model.GetSymbolInfo(id).Symbol, local)
                        && !(id.Parent is MemberAccessExpressionSyntax back && attachedBy != null && GodotMadeRead(back, local, model) != null))
                    {
                        usedAfter = true;
                        break;
                    }
                }
            }
            // A scene's root can be of a class that extends this one, which only the addon knows: it adds what else that is
            // to this line (godot/addons/purr/build/purr_build_csharp.gd, with_scene_values)
            string whole = IdentityTypes().Any(t => !Same(t, spawnedType) && Lineage(t).Any(c => Same(c, spawnedType))) ? $" // @spawn {sceneId} {Qualified(spawnedType)}" : "";
            string spawnCall = "Spawn(" + string.Join(", ", comps) + ");" + whole;
            Line(depth, usedAfter || spawnParent != null ? $"Entity<{ComponentName(spawnedType)}> {local.Name} = {spawnCall}" : spawnCall);
            if (spawnParent != null)
                Line(depth, $"{local.Name}.SetParent({spawnParent}, false);");
            return consumed;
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
        string GodotSceneValues(int scene, string component)
        {
            string name = $"GodotScene{scene}_{component.Replace(".", "_")}";
            return Use(name, $"{component} {name}() {{ return {component} {{ }}; }} // @scene {scene} {component}\n");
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
            string test = GodotNodeTypeTest(pattern, pattern.Expression, ClassOf(inner, model), named);
            return negated && test != null ? "!" + test : test;
        }

        string GodotIsType(BinaryExpressionSyntax b)
        {
            if (!IsGodotHost || code == null || !b.IsKind(SyntaxKind.IsExpression)) return null;
            var exprType = model.GetTypeInfo(b.Left).Type;
            if (exprType == null || (!IsGodotEntityNode(exprType) && !IsIdentity(exprType)))
                return null;
            return GodotNodeTypeTest(b, b.Left, model.GetTypeInfo(b.Right).Type);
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
            return p.Name is "CollisionLayer" or "CollisionMask" || IsGodotProcessMode(p) || IsGodotRay(p.ContainingType)
                || p.Name is "Position" or "GlobalPosition" or "Quaternion" or "Rotation" or "LinearVelocity" or "AngularVelocity"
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

        // A property whose uint is the bits of layers: a body's, or an agent's
        static bool IsGodotLayers(ISymbol symbol) => symbol is IPropertySymbol layers
            && (layers.Name is "CollisionLayer" or "CollisionMask" && IsGodot(layers.ContainingType) || layers.Name == "NavigationLayers" && IsAgent(layers.ContainingType));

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
            if (GodotProcessWritten(assign, at, depth) || GodotRayWritten(assign, at, depth)) return true;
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
                && assignLeftSym.Name is "Position" or "GlobalPosition" or "Quaternion" or "Rotation" or "GlobalRotation" or "LinearVelocity" or "AngularVelocity"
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
