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

        void GodotLearnSpawns(Facts f)
        {
            if (!IsGodotHost || f?.Code == null) return;
            var m = f.Model;
            foreach (var block in f.Code.DescendantNodesAndSelf().OfType<BlockSyntax>())
            {
                var stmts = block.Statements;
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
                    for (int j = i + 1; j < stmts.Count; j++)
                    {
                        if (stmts[j] is LocalDeclarationStatementSyntax interDecl
                            && !IsGodotInstantiateDecl(interDecl, m)
                            && !ReferencesLocal(interDecl, local, m))
                        {
                            continue;
                        }
                        if (stmts[j] is ExpressionStatementSyntax es)
                        {
                            if (es.Expression is AssignmentExpressionSyntax assign && assign.IsKind(SyntaxKind.SimpleAssignmentExpression)
                                && Strip(assign.Left) is MemberAccessExpressionSyntax ma
                                && Same(m.GetSymbolInfo(Strip(ma.Expression)).Symbol, local))
                            {
                                f.SetInSpawn.Add(assign.Left);
                                continue;
                            }
                            if (es.Expression is InvocationExpressionSyntax call && m.GetSymbolInfo(call).Symbol is IMethodSymbol cm)
                            {
                                if (cm.Name == "GiveOwnership" && call.ArgumentList.Arguments.Count == 1
                                    && Same(m.GetSymbolInfo(Strip(ReceiverOf(call))).Symbol, local))
                                {
                                    f.SetInSpawn.Add(call);
                                    continue;
                                }
                                if (IsChunksType(cm.ContainingType) && cm.Name == "Attach"
                                    && call.ArgumentList.Arguments.Count == 2
                                    && Same(m.GetSymbolInfo(Strip(call.ArgumentList.Arguments[0].Expression)).Symbol, local))
                                {
                                    f.SetInSpawn.Add(call);
                                    continue;
                                }
                                if (IsGodot(cm.ContainingType) && (cm.Name == "AddSibling" || cm.Name == "AddChild")
                                    && call.ArgumentList.Arguments.Count >= 1
                                    && Same(m.GetSymbolInfo(Strip(call.ArgumentList.Arguments[0].Expression)).Symbol, local))
                                {
                                    f.SetInSpawn.Add(call);
                                    break;
                                }
                            }
                        }
                        break;
                    }
                }
            }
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
                else if (symbol.Name == "Rewind" && self)
                {
                    if (IsGodot3DBody(nodeType)) f.GodotBody3D = Max(f.GodotBody3D, Access.Read);
                    else if (IsGodot2DBody(nodeType)) f.GodotBody2D = Max(f.GodotBody2D, Access.Read);
                }
                return;
            }
            if (!IsGodot(owner)) return;
            if (owner.Name is "PhysicsRayQueryParameters3D" or "PhysicsRayQueryParameters2D"
                or "PhysicsShapeQueryParameters3D" or "PhysicsShapeQueryParameters2D"
                or "SphereShape3D" or "BoxShape3D" or "CapsuleShape3D"
                or "CircleShape2D" or "RectangleShape2D" or "CapsuleShape2D"
                or "Transform3D" or "Transform2D")
                return;
            if (GodotLearnVehicle(f, node, symbol, receiver, self) || receiver != null && GodotLearnShape(f, f.Model.GetTypeInfo(receiver).Type, IsWritten(node)))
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
                    if (kind == "" && (symbol.Name is "GlobalRotation" or "GlobalBasis" || symbol.Name == "GlobalTransform" && GodotBasisRead(node)))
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
                || GodotBasisPart(node, symbol)))
            {
                f.World = Max(f.World, IsWritten(node) ? Access.Write : Access.Read);
                if ((symbol.Name is "Position" or "GlobalPosition" or "Quaternion" or "Rotation" or "GlobalRotation" || GodotBasisPart(node, symbol))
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

            if (GodotLearnShapeSearch(f, call, method) || receiver != null && GodotLearnShape(f, f.Model.GetTypeInfo(receiver).Type, method.Name == "SetDeferred"))
                return;
            if (receiver != null && IsGodotWheel(f.Model.GetTypeInfo(receiver).Type))
            {
                f.World = Max(f.World, Access.Read);
                return;
            }
            if (IsGodotHierarchyCall(method))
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
        (string entity, string label) godotTransformEdit;

        string GodotTransformRead(ExpressionSyntax receiver, SyntaxNode at, string entity)
        {
            if (godotTransformEdit.entity == entity && Path(receiver) != null)
                return godotTransformEdit.label;
            return TheWorld(at) + ".Get<Transform>(" + entity + ")";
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
                if (HasBody3D(rtype)) return TheWorld(at) + ".Get<Box3D.Body>(" + ent + ").rotation";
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
                if (HasBody3D(rtype)) return TheWorld(at) + ".Get<Box3D.Body>(" + ent + ").rotation";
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
                turned = "Math.Mul(Math.Inverse(" + UnityRotationOf() + "(" + TheWorld(a) + ".ParentToWorld(" + OwnEntity(a) + "))), " + turned + ")";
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
                    if (flat) return "Godot.Angle(" + GodotWorldRotationExpr(null, at) + ")";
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
                        return self ? "body.rewind" : TheWorld(m) + ".Get<" + (HasBody2D(model.GetTypeInfo(ReceiverOf(m)).Type) ? "Box2D.Body" : "Box3D.Body") + ">(" + EntityText(ReceiverOf(m)) + ").rewind";
                }
            }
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
                    if (GodotSaid.TryGetValue(symbol.Name, out var said) && IsGodotCar(rtype))
                        return IsWritten(m) ? GodotVehicleWritten(m, symbol.Name) : TheWorld(m) + ".Get<Vehicles.Vehicle>(" + ent + ")." + said.Field;
                    bool b3 = HasBody3D(rtype), b2 = HasBody2D(rtype);
                    bool flat = !b2 && IsGodotFlat(rtype);
                    switch (symbol.Name)
                    {
                        case "Position":
                        case "GlobalPosition":
                            if (b3) return TheWorld(m) + ".Get<Box3D.Body>(" + ent + ").position";
                            if (b2) return TheWorld(m) + ".Get<Box2D.Body>(" + ent + ").position";
                            // Its place in the world: what is above it, times its own (Purr's `position` of a Transform it holds)
                            if (symbol.Name == "GlobalPosition") return TheWorld(m) + ".LocalToWorld(" + ent + ").c3" + (flat ? ".xy" : ".xyz");
                            return GodotTransformRead(ReceiverOf(m), m, ent) + ".localPosition" + (flat ? ".xy" : "");
                        case "Rotation":
                        case "GlobalRotation":
                            if (b2) return TheWorld(m) + ".Get<Box2D.Body>(" + ent + ").angle";
                            if (b3) return GodotRotationAngles(TheWorld(m) + ".Get<Box3D.Body>(" + ent + ").rotation");
                            var turn = symbol.Name == "Rotation" ? GodotRotationExpr(ReceiverOf(m), m) : GodotWorldRotationExpr(ReceiverOf(m), m);
                            return flat ? "Godot.Angle(" + turn + ")" : GodotRotationAngles(turn);
                        case "Quaternion":
                            if (b3) return TheWorld(m) + ".Get<Box3D.Body>(" + ent + ").rotation";
                            return GodotTransformRead(ReceiverOf(m), m, ent) + ".localRotation";
                        case "LinearVelocity":
                            if (b3) return TheWorld(m) + ".Get<Box3D.Body>(" + ent + ").velocity";
                            if (b2) return TheWorld(m) + ".Get<Box2D.Body>(" + ent + ").velocity";
                            break;
                        case "AngularVelocity":
                            if (b3) return TheWorld(m) + ".Get<Box3D.Body>(" + ent + ").angularVelocity";
                            if (b2) return TheWorld(m) + ".Get<Box2D.Body>(" + ent + ").spin";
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

        string GodotNodeCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (!IsGodotHost || method == null) return null;
            var owner = method.ContainingType;
            // Valid spawns are consumed as a block by GodotSpawnStatements before expression lowering.
            if (method.Name == "Instantiate" && IsGodotPackedScene(owner))
                return RefuseAt(call, "PGC0003", GodotSpawnAdvice);
            var receiver = ReceiverOf(call);
            bool self = code != null && SelfEntity(receiver, code);

            if (receiver != null && code != null && IsGodot(owner) && IsGodotWheel(model.GetTypeInfo(receiver).Type)
                && GodotWheelCall(call, method, receiver) is string wheel)
                return wheel;
            if (IsGodotShapeSearch(method))
                return GodotShapeSearch(call, method);
            if (receiver != null && code != null && IsGodot(owner) && IsGodotShape(model.GetTypeInfo(receiver).Type))
                return GodotShapeCall(call, method, receiver);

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
                    return "await Wait." + (unscaled ? "UnscaledSeconds(" : "Seconds(") + Expression(Given(0)) + ")";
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
            for (int j = index + 1; j < statements.Count; j++)
            {
                if (statements[j] is LocalDeclarationStatementSyntax interDecl
                    && !IsGodotInstantiateDecl(interDecl, model)
                    && !ReferencesLocal(interDecl, local, model))
                {
                    continue;
                }
                if (statements[j] is ExpressionStatementSyntax es)
                {
                    if (es.Expression is AssignmentExpressionSyntax assign && assign.IsKind(SyntaxKind.SimpleAssignmentExpression)
                        && Strip(assign.Left) is MemberAccessExpressionSyntax ma
                        && Same(model.GetSymbolInfo(Strip(ma.Expression)).Symbol, local))
                    {
                        lastTouch = j;
                        continue;
                    }
                    if (es.Expression is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol cm)
                    {
                        if (cm.Name == "GiveOwnership" && call.ArgumentList.Arguments.Count == 1
                            && Same(model.GetSymbolInfo(Strip(ReceiverOf(call))).Symbol, local))
                        {
                            lastTouch = j;
                            continue;
                        }
                        if (IsChunksType(cm.ContainingType) && cm.Name == "Attach"
                            && call.ArgumentList.Arguments.Count == 2
                            && Same(model.GetSymbolInfo(Strip(call.ArgumentList.Arguments[0].Expression)).Symbol, local))
                        {
                            lastTouch = j;
                            continue;
                        }
                        if (IsGodot(cm.ContainingType) && (cm.Name == "AddSibling" || cm.Name == "AddChild")
                            && call.ArgumentList.Arguments.Count >= 1
                            && Same(model.GetSymbolInfo(Strip(call.ArgumentList.Arguments[0].Expression)).Symbol, local))
                        {
                            lastTouch = j;
                            break;
                        }
                    }
                }
                interruption = statements[j];
                break;
            }
            return lastTouch;
        }

        // Only reached for an attachment the spawn scan couldn't consume. Use the same scan for its first interruption.
        string GodotUnfinishedSpawn(InvocationExpressionSyntax attach, string name)
        {
            if (attach.Parent?.Parent is BlockSyntax block && attach.ArgumentList.Arguments.Count > 0
                && model.GetSymbolInfo(Strip(attach.ArgumentList.Arguments[0].Expression)).Symbol is ILocalSymbol local
                && local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax() is VariableDeclaratorSyntax variable
                && variable.Parent?.Parent is LocalDeclarationStatementSyntax decl && decl.Parent == block
                && decl.Declaration.Variables.Count == 1 && IsGodotInstantiateDecl(decl, model))
            {
                GodotSpawnLastTouch(block.Statements, block.Statements.IndexOf(decl), local, out var interruption);
                if (interruption is ExpressionStatementSyntax statement && statement.SpanStart < attach.SpanStart)
                {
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
            string spawnParent = null;
            string posExpr = null, rotExpr = null, speedExpr = null, spinExpr = null, ownerExpr = null, chunkExpr = null;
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
                        if (memberName is "Position" or "GlobalPosition") posExpr = rhs;
                        else if (memberName == "Quaternion") rotExpr = rhs;
                        else if (memberName is "Rotation" or "GlobalRotation" && model.GetSymbolInfo(ma).Symbol is IPropertySymbol turn && IsGodot(turn.ContainingType))
                            rotExpr = IsGodot2DBody(spawnedType) ? rhs : (IsGodotFlat(spawnedType) ? "Godot.Turn" : "quaternion.Euler") + "(" + rhs + ")";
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
                            if (cm.Name == "AddChild" && !IsGodotBodyNode(spawnedType))
                            {
                                var receiver = ReceiverOf(call);
                                var parentType = receiver == null ? code.Identity : model.GetTypeInfo(receiver).Type;
                                if (IsIdentity(parentType) && !IsGodotBodyNode(parentType))
                                    spawnParent = GodotHierarchyEntity(call, receiver, false);
                            }
                            break;
                        }
                    }
                }
            }

            From(statements[index]);
            var comps = new List<string>();
            foreach (var c in chain)
            {
                string compName = ComponentName(c);
                var cf = fieldsByComp[c];
                // What the Inspector sets on the scene's root, which the addon's bake knows, and over it what the code sets
                if (c.GetMembers().Any(m => m is IFieldSymbol or IPropertySymbol && m.GetAttributes().Any(a => a.AttributeClass?.Name == "ExportAttribute") && FieldKind(m) == "state"))
                {
                    string inScene = GodotSceneValues(sceneId, Qualified(c)) + "()";
                    if (cf.Count > 0)
                    {
                        string made = FreshName(statements[index], local.Name + compName.Replace(".", "_"));
                        Line(depth, "mut " + compName + " " + made + " = " + inScene + ";");
                        foreach (string set in cf)
                            Line(depth, made + "." + set + ";");
                        inScene = made;
                    }
                    comps.Add(inScene);
                    continue;
                }
                comps.Add(cf.Count == 0 ? compName : compName + " { " + string.Join(", ", cf) + " }");
            }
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
                comps.Add($"Transform {{ localPosition = {posExpr}, localRotation = {rotExpr} }}");
            }
            comps.Add($"GodotScene {{ scene = {sceneId} }}");
            if (ownerExpr != null)
                comps.Add($"Owner {{ player = {ownerExpr} }}");
            if (chunkExpr != null)
                comps.Add($"Visibility {{ group = {chunkExpr}.group }}");

            bool usedAfter = false;
            for (int k = index + consumed; k < statements.Count && !usedAfter; k++)
            {
                foreach (var id in statements[k].Under<IdentifierNameSyntax>())
                {
                    if (id.Identifier.ValueText == local.Name && Same(model.GetSymbolInfo(id).Symbol, local))
                    {
                        usedAfter = true;
                        break;
                    }
                }
            }
            string spawnCall = "Spawn(" + string.Join(", ", comps) + ");";
            Line(depth, usedAfter || spawnParent != null ? $"Entity<{ComponentName(spawnedType)}> {local.Name} = {spawnCall}" : spawnCall);
            if (spawnParent != null)
                Line(depth, $"{local.Name}.SetParent({spawnParent}, false);");
            return consumed;
        }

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
            string test = GodotNodeTypeTest(pattern, pattern.Expression, ClassOf(inner, model));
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

        string GodotNodeTypeTest(ExpressionSyntax at, ExpressionSyntax value, ITypeSymbol targetType)
        {
            if (targetType == null) return null;
            string component = IsIdentity(targetType) ? ComponentName(targetType) : !IsGodot(targetType) ? null : targetType.Name switch
            {
                "RigidBody3D" => "Box3D.Body",
                "RigidBody2D" => "Box2D.Body",
                "VehicleBody3D" => "Vehicles.Vehicle",
                "VehicleWheel3D" => "Vehicles.VehicleWheel",
                "CollisionShape3D" or "CollisionShape2D" or "CollisionPolygon2D" when GodotShapesReached() => "Godot.CollisionShape",
                "CharacterBody3D" => "Godot.Character3D",
                "CharacterBody2D" => "Godot.Character2D",
                _ => null,
            };
            return component == null ? null : TheWorld(at) + ".Has<" + component + ">(" + EntityText(value) + ")";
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

        // ---- Godot physics queries (IntersectRay, IntersectShape, Rewind3D/2D) ----

        readonly HashSet<ISymbol> godotRewindSpaces = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        readonly Dictionary<ISymbol, (string kind, Dictionary<string, string> props)> godotShapeVars = new Dictionary<ISymbol, (string, Dictionary<string, string>)>(SymbolEqualityComparer.Default);
        readonly Dictionary<ISymbol, (string pos, string rot, bool is2d)> godotTransformVars = new Dictionary<ISymbol, (string, string, bool)>(SymbolEqualityComparer.Default);
        readonly Dictionary<ISymbol, string> godotShapeQueryShapes = new Dictionary<ISymbol, string>(SymbolEqualityComparer.Default);
        readonly HashSet<ISymbol> godotOverlapLists = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        // A shape query whose `Exclude` is this body's own `GetRid()` alone: its cast passes the body by
        readonly HashSet<ISymbol> godotShapeQueryExcludesSelf = new HashSet<ISymbol>(SymbolEqualityComparer.Default);
        // `var f = space.CastMotion(query);`: `f[0]` and `f[1]` are its fraction
        readonly HashSet<ISymbol> godotCastMotions = new HashSet<ISymbol>(SymbolEqualityComparer.Default);

        // Whether a query is cast by `CastMotion` in the code: only then is its `Motion` a local
        bool GodotCastsMotion(ISymbol query) =>
            query != null && code?.Code != null && code.Code.Under<InvocationExpressionSyntax>().Any(c =>
                c.ArgumentList.Arguments.Count == 1 && model.GetSymbolInfo(c).Symbol is IMethodSymbol m && IsGodot(m.ContainingType) && m.Name == "CastMotion"
                && Same(model.GetSymbolInfo(Strip(c.ArgumentList.Arguments[0].Expression)).Symbol, query));

        // `Exclude = new Godot.Collections.Array<Rid> { GetRid() }` (or `[GetRid()]`): this body's own, alone
        bool GodotExcludesSelf(ExpressionSyntax value)
        {
            var given = Strip(value);
            List<ExpressionSyntax> items = null;
            if (given is BaseObjectCreationExpressionSyntax made && made.Initializer != null && (made.ArgumentList == null || made.ArgumentList.Arguments.Count == 0))
                items = made.Initializer.Expressions.ToList();
            // `[GetRid()]`, by its kind's name: the analyzer's Roslyn has no collection expressions
            else if (given.GetType().Name == "CollectionExpressionSyntax")
                items = given.ChildNodes().Select(element => element.ChildNodes().OfType<ExpressionSyntax>().FirstOrDefault()).ToList();
            if (items != null && items.Any(i => i == null))
                return false;
            return items != null && items.Count == 1 && Strip(items[0]) is InvocationExpressionSyntax rid && rid.ArgumentList.Arguments.Count == 0
                && model.GetSymbolInfo(rid).Symbol is IMethodSymbol m && m.Name == "GetRid" && SelfEntity(ReceiverOf(rid), code);
        }

        // `f[0]`, `f[1]` of a CastMotion's result: the fraction of the motion it makes before it meets something. Null
        // for any other element read.
        string GodotCastFraction(ElementAccessExpressionSyntax el)
        {
            if (!IsGodotHost || !(model.GetSymbolInfo(Strip(el.Expression)).Symbol is ISymbol cast) || !godotCastMotions.Contains(cast))
                return null;
            if (el.ArgumentList.Arguments.Count == 1 && model.GetConstantValue(el.ArgumentList.Arguments[0].Expression).Value is int i && (i == 0 || i == 1))
                return cast.Name + "_fraction";
            return Refused(el, $"A cast's result has two fractions: read `{cast.Name}[0]` (how far it moves safely) or `{cast.Name}[1]`.");
        }

        bool IsGodotRewindSpace(ExpressionSyntax expr)
        {
            var s = Strip(expr);
            if (s is InvocationExpressionSyntax inv && model.GetSymbolInfo(inv).Symbol is IMethodSymbol m
                && IsPurr(m.ContainingType, "Simulated") && m.Name is "Rewind3D" or "Rewind2D")
                return true;
            var sym = model.GetSymbolInfo(s).Symbol;
            return sym != null && godotRewindSpaces.Contains(sym);
        }

        static string FormatGodotShape(string kind, Dictionary<string, string> props)
        {
            switch (kind)
            {
                case "SphereShape3D":
                    return $"Box3D.Sphere {{ radius = {(props.TryGetValue("Radius", out var sr) ? sr : "0.5")} }}";
                case "BoxShape3D":
                    return $"Box3D.Box {{ size = {(props.TryGetValue("Size", out var bs) ? bs : "float3(1, 1, 1)")} }}";
                case "CapsuleShape3D":
                    return $"Box3D.Capsule {{ radius = {(props.TryGetValue("Radius", out var cr) ? cr : "0.5")}, height = {(props.TryGetValue("Height", out var ch) ? ch : "2.0")} }}";
                case "CircleShape2D":
                    return $"Box2D.Circle {{ radius = {(props.TryGetValue("Radius", out var c2r) ? c2r : "10.0")} }}";
                case "RectangleShape2D":
                    return $"Box2D.Box {{ size = {(props.TryGetValue("Size", out var r2s) ? r2s : "float2(20, 20)")} }}";
                case "CapsuleShape2D":
                    return $"Box2D.Capsule {{ radius = {(props.TryGetValue("Radius", out var cap2r) ? cap2r : "10.0")}, height = {(props.TryGetValue("Height", out var cap2h) ? cap2h : "30.0")} }}";
            }
            return null;
        }

        string GodotShapePurrExpr(ExpressionSyntax expr)
        {
            var s = Strip(expr);
            var sym = model.GetSymbolInfo(s).Symbol;
            if (sym != null && godotShapeVars.TryGetValue(sym, out var stored))
                return FormatGodotShape(stored.kind, stored.props);
            if (s is ObjectCreationExpressionSyntax obj && model.GetTypeInfo(obj).Type is INamedTypeSymbol st && IsGodot(st))
            {
                var props = new Dictionary<string, string>(StringComparer.Ordinal);
                if (obj.Initializer != null)
                {
                    foreach (var item in obj.Initializer.Expressions.OfType<AssignmentExpressionSyntax>())
                        props[item.Left.ToString()] = Expression(item.Right);
                }
                return FormatGodotShape(st.Name, props);
            }
            return null;
        }

        (string pos, string rot) GodotTransformParts(ExpressionSyntax expr, bool is2d)
        {
            var s = Strip(expr);
            var sym = model.GetSymbolInfo(s).Symbol;
            if (sym != null && godotTransformVars.TryGetValue(sym, out var tv))
                return (tv.pos, tv.rot);
            if (GodotTranslated(s) is InvocationExpressionSyntax moved)
            {
                var (from, turned) = GodotTransformParts(ReceiverOf(moved), is2d);
                return ("(" + from + " + " + Expression(moved.ArgumentList.Arguments[0].Expression) + ")", turned);
            }
            // `GlobalTransform` (or `Transform`) of this node: its place and its turn, as GDScript's `global_transform`
            if (sym is IPropertySymbol own && IsGodot(own.ContainingType) && own.Name is "GlobalTransform" or "Transform" && !own.IsStatic
                && SelfEntity((s as MemberAccessExpressionSyntax)?.Expression, code)
                && GodotOwnProperty(s, "GlobalPosition") is string place && GodotOwnProperty(s, is2d ? "Rotation" : "Quaternion") is string turn)
                return (place, turn);
            if (s is ObjectCreationExpressionSyntax obj)
            {
                if (obj.ArgumentList != null && obj.ArgumentList.Arguments.Count == 2)
                {
                    var args = obj.ArgumentList.Arguments;
                    if (!is2d)
                    {
                        string rotExpr = Strip(args[0].Expression).ToString() == "Basis.Identity"
                            ? "quaternion.identity" : $"quaternion({Expression(args[0].Expression)})";
                        return (Expression(args[1].Expression), rotExpr);
                    }
                    return (Expression(args[1].Expression), Expression(args[0].Expression));
                }
                if (obj.Initializer != null)
                {
                    string pos = is2d ? "float2(0, 0)" : "float3(0, 0, 0)";
                    string rot = is2d ? "0.0" : "quaternion.identity";
                    foreach (var item in obj.Initializer.Expressions.OfType<AssignmentExpressionSyntax>())
                    {
                        string k = item.Left.ToString();
                        if (k == "Origin") pos = Expression(item.Right);
                        else if (k == "Basis" && !is2d)
                            rot = Strip(item.Right).ToString() == "Basis.Identity" ? "quaternion.identity" : $"quaternion({Expression(item.Right)})";
                    }
                    return (pos, rot);
                }
            }
            if (!is2d)
                return ("float3(0, 0, 0)", "quaternion.identity");
            return ("float2(0, 0)", "0.0");
        }

        // A statement GodotWritten writes its own way, in an Edit or as several lines: another node's place,
        // turn or velocity set, and a layer or a mask set. Alone after an `if` or a `foreach`, it is a block there.
        bool GodotWrites(StatementSyntax statement)
        {
            if (!IsGodotHost || code == null || !(statement is ExpressionStatementSyntax es))
                return false;
            if (es.Expression is InvocationExpressionSyntax call)
                return model.GetSymbolInfo(call).Symbol is IMethodSymbol m && IsGodot(m.ContainingType)
                    && m.Name is "SetCollisionLayerValue" or "SetCollisionMaskValue";
            if (!(es.Expression is AssignmentExpressionSyntax set) || !(model.GetSymbolInfo(Strip(set.Left)).Symbol is IPropertySymbol p) || !IsGodot(p.ContainingType))
                return false;
            return p.Name is "CollisionLayer" or "CollisionMask"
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
                Line(depth, $"Godot.SetFilter(filter, layers.layer, layers.mask, {(kind is "Area2D" or "Area3D" ? "true" : "false")});");
                if (!isLayer && kind is "Character2D" or "Character3D") Line(depth, "character.meets = layers.mask;");
                return;
            }
            string ent = EntityText(receiver), world = TheWorld(at);
            Line(depth, $"Godot.{(isLayer ? "SetLayer" : "SetMask")}({world}, {ent}, {value($"{world}.Get<Godot.Layers>({ent}).{field}")});");
        }

        // Godot exposes uint masks. A signed 32-bit value widened to long must not set our private filter bits.
        string GodotLayerBits(ExpressionSyntax value) => $"long({Expression(value)}) & 0xFFFFFFFFL";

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
                && lm.Name is "SetCollisionLayerValue" or "SetCollisionMaskValue" && layerCall.ArgumentList.Arguments.Count == 2)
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
            // `CollisionLayer = expr;` / `this.CollisionLayer = expr;` / `other.CollisionLayer = expr;` (and `CollisionMask`)
            var assignLeftSym = model.GetSymbolInfo(Strip(assign.Left)).Symbol;
            // Another entity's Godot transform/body property assignment (`other.Position = ...;`, `other.Quaternion = ...;`)
            if (assignLeftSym != null && IsGodot(assignLeftSym.ContainingType)
                && assignLeftSym.Name is "Position" or "GlobalPosition" or "Quaternion" or "Rotation" or "LinearVelocity" or "AngularVelocity"
                && Strip(assign.Left) is MemberAccessExpressionSyntax otherMa
                && !SelfEntity(otherMa.Expression, code) && !IsGodotWheel(model.GetTypeInfo(otherMa.Expression).Type) && !IsGodotShape(model.GetTypeInfo(otherMa.Expression).Type))
            {
                var rtype = model.GetTypeInfo(Strip(otherMa.Expression)).Type;
                if (IsIdentity(rtype) || IsGodotEntityNode(rtype))
                {
                    bool b3 = HasBody3D(rtype), b2 = HasBody2D(rtype);
                    string comp = null, field = null;
                    switch (assignLeftSym.Name)
                    {
                        case "Position":
                        case "GlobalPosition":
                            comp = b3 ? "Box3D.Body" : b2 ? "Box2D.Body" : "Transform";
                            field = (b3 || b2 || assignLeftSym.Name == "GlobalPosition") ? "position" : "localPosition";
                            break;
                        case "Rotation":
                            // A number in 2D; in 3D Godot's angles, which make its rotation whole
                            if (b2) { comp = "Box2D.Body"; field = "angle"; }
                            else if (!assign.IsKind(SyntaxKind.SimpleAssignmentExpression))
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
                        var outerEdit = godotTransformEdit;
                        if (comp == "Transform")
                            godotTransformEdit = (ent, ev);
                        string rhs;
                        try { rhs = Expression(assign.Right); }
                        finally { godotTransformEdit = outerEdit; }
                        if (assignLeftSym.Name == "Rotation" && !b2)
                            rhs = (IsGodotFlat(rtype) ? "Godot.Turn" : "quaternion.Euler") + "(" + rhs + ")";
                        string op = assign.OperatorToken.Text;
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

        // Recognizes Godot physics query setup (`GetWorld3D().DirectSpaceState`, `Simulated.Rewind3D()`,
        // `PhysicsRayQueryParameters3D/2D`, `PhysicsShapeQueryParameters3D/2D`, `SphereShape3D`/`BoxShape3D`/etc.,
        // `Transform3D`/`Transform2D`, `IntersectRay`, `IntersectShape`) and lowers to Box3D/Box2D Raycast / Rewind / Overlap with QueryFilter.
        int GodotPhysicsQueryStatement(IReadOnlyList<StatementSyntax> statements, int index, int depth)
        {
            if (!IsGodotHost || code == null) return 0;

            if (statements[index] is ExpressionStatementSyntax written && GodotWritten(written.Expression, written, depth))
                return 1;

            // Property mutations on shape/transform/query objects (`sphere.Radius = ...; tr.Origin = ...; query.CollisionMask = ...;`)
            if (statements[index] is ExpressionStatementSyntax es && es.Expression is AssignmentExpressionSyntax assign)
            {
                // `lhs = space.IntersectShape(query[, maxResults]).Count;`
                if (Strip(assign.Right) is MemberAccessExpressionSyntax countMa && countMa.Name.Identifier.ValueText == "Count"
                    && Strip(countMa.Expression) is InvocationExpressionSyntax shapeCountCall
                    && model.GetSymbolInfo(shapeCountCall).Symbol is IMethodSymbol scm
                    && IsGodot(scm.ContainingType) && scm.Name == "IntersectShape" && shapeCountCall.ArgumentList.Arguments.Count >= 1)
                {
                    EmitGodotIntersectShapeCount(statements[index], shapeCountCall, scm, $"{Expression(assign.Left)} = ", depth);
                    return 1;
                }
            }
            if (statements[index] is ExpressionStatementSyntax es2 && es2.Expression is AssignmentExpressionSyntax assign2
                && assign2.Left is MemberAccessExpressionSyntax lhs)
            {
                var qSym = model.GetSymbolInfo(Strip(lhs.Expression)).Symbol;
                var qType = model.GetTypeInfo(Strip(lhs.Expression)).Type as INamedTypeSymbol;
                string prop = lhs.Name.Identifier.ValueText;

                if (qSym != null && godotShapeVars.TryGetValue(qSym, out var sv))
                {
                    sv.props[prop] = Expression(assign2.Right);
                    return 1;
                }
                if (qSym != null && godotTransformVars.TryGetValue(qSym, out var tv))
                {
                    string pos = tv.pos, rot = tv.rot;
                    if (prop == "Origin") pos = Expression(assign2.Right);
                    else if (prop == "Basis" && !tv.is2d)
                        rot = Strip(assign2.Right).ToString() == "Basis.Identity" ? "quaternion.identity" : $"quaternion({Expression(assign2.Right)})";
                    godotTransformVars[qSym] = (pos, rot, tv.is2d);
                    return 1;
                }
                if (qType != null && IsGodot(qType)
                    && qType.Name is "PhysicsRayQueryParameters3D" or "PhysicsRayQueryParameters2D"
                        or "PhysicsShapeQueryParameters3D" or "PhysicsShapeQueryParameters2D")
                {
                    string qName = Strip(lhs.Expression).ToString();
                    bool is2d = qType.Name.EndsWith("2D", StringComparison.Ordinal);
                    From(statements[index]);
                    switch (prop)
                    {
                        case "CollisionMask":
                            Line(depth, $"{qName}_mask = {GodotQueryMask(assign2.Right)};");
                            return 1;
                        case "CollideWithAreas":
                            Line(depth, $"{qName}_areas = {Expression(assign2.Right)};");
                            return 1;
                        case "From":
                            Line(depth, $"{qName}_from = {Expression(assign2.Right)};");
                            return 1;
                        case "To":
                            Line(depth, $"{qName}_to = {Expression(assign2.Right)};");
                            return 1;
                        case "Shape":
                            if (qSym != null && GodotShapePurrExpr(assign2.Right) is string se)
                                godotShapeQueryShapes[qSym] = se;
                            return 1;
                        case "Transform":
                            var (p, r) = GodotTransformParts(assign2.Right, is2d);
                            Line(depth, $"{qName}_pos = {p};");
                            Line(depth, $"{qName}_rot = {r};");
                            return 1;
                        case "Motion" when GodotCastsMotion(qSym):
                            Line(depth, $"{qName}_motion {assign2.OperatorToken.Text} {Expression(assign2.Right)};");
                            return 1;
                        case "Exclude":
                            if (qSym != null && GodotExcludesSelf(assign2.Right))
                                godotShapeQueryExcludesSelf.Add(qSym);
                            else if (qSym != null)
                                godotShapeQueryExcludesSelf.Remove(qSym);
                            return 1;
                    }
                    return 1;
                }
                // `query.Transform.Origin = pos;`
                if (prop == "Origin" && lhs.Expression is MemberAccessExpressionSyntax trAccess
                    && trAccess.Name.Identifier.ValueText == "Transform")
                {
                    var qType2 = model.GetTypeInfo(Strip(trAccess.Expression)).Type as INamedTypeSymbol;
                    if (qType2 != null && IsGodot(qType2) && qType2.Name is "PhysicsShapeQueryParameters3D" or "PhysicsShapeQueryParameters2D")
                    {
                        From(statements[index]);
                        Line(depth, $"{Strip(trAccess.Expression)}_pos = {Expression(assign2.Right)};");
                        return 1;
                    }
                }
            }

            if (statements[index] is LocalDeclarationStatementSyntax decl && decl.Declaration.Variables.Count == 1
                && decl.Declaration.Variables[0].Initializer != null)
            {
                var varDecl = decl.Declaration.Variables[0];
                var varSym = model.GetDeclaredSymbol(varDecl) as ILocalSymbol;
                var init = Strip(varDecl.Initializer.Value);
                var initType = model.GetTypeInfo(init).Type as INamedTypeSymbol;

                // `var n = space.IntersectShape(query[, maxResults]).Count;`
                if (init is MemberAccessExpressionSyntax declCountMa && declCountMa.Name.Identifier.ValueText == "Count"
                    && Strip(declCountMa.Expression) is InvocationExpressionSyntax declShapeCountCall
                    && model.GetSymbolInfo(declShapeCountCall).Symbol is IMethodSymbol dscm
                    && IsGodot(dscm.ContainingType) && dscm.Name == "IntersectShape" && declShapeCountCall.ArgumentList.Arguments.Count >= 1)
                {
                    string vname = varDecl.Identifier.ValueText;
                    code.Taken.Add(vname);
                    EmitGodotIntersectShapeCount(statements[index], declShapeCountCall, dscm, $"int {vname} = ", depth);
                    return 1;
                }

                // `var space = GetWorld3D().DirectSpaceState;` / `var space = Simulated.Rewind3D();`
                if (initType != null && IsGodot(initType) && initType.Name is "PhysicsDirectSpaceState3D" or "PhysicsDirectSpaceState2D")
                {
                    if (varSym != null && IsGodotRewindSpace(init))
                        godotRewindSpaces.Add(varSym);
                    return 1; // consumed: Purr passes `physics` (or `physics.Rewind(...)`) directly
                }

                // `var tr = Transform3D.Identity;` / `var tr = new Transform3D(Basis.Identity, pos);`
                if (initType != null && IsGodot(initType) && initType.Name is "Transform3D" or "Transform2D")
                {
                    bool is2d = initType.Name == "Transform2D";
                    var (p, r) = GodotTransformParts(init, is2d);
                    if (varSym != null)
                        godotTransformVars[varSym] = (p, r, is2d);
                    return 1;
                }

                // `var shape = new SphereShape3D { Radius = 2.5f };` / `var shape = new SphereShape3D();`
                if (initType != null && IsGodot(initType)
                    && initType.Name is "SphereShape3D" or "BoxShape3D" or "CapsuleShape3D"
                        or "CircleShape2D" or "RectangleShape2D" or "CapsuleShape2D")
                {
                    var props = new Dictionary<string, string>(StringComparer.Ordinal);
                    if (init is ObjectCreationExpressionSyntax obj && obj.Initializer != null)
                    {
                        foreach (var item in obj.Initializer.Expressions.OfType<AssignmentExpressionSyntax>())
                            props[item.Left.ToString()] = Expression(item.Right);
                    }
                    if (varSym != null)
                        godotShapeVars[varSym] = (initType.Name, props);
                    return 1;
                }

                // `var query = PhysicsRayQueryParameters3D.Create(from, to[, mask]);`
                if (initType != null && IsGodot(initType) && initType.Name is "PhysicsRayQueryParameters3D" or "PhysicsRayQueryParameters2D")
                {
                    string qName = varDecl.Identifier.ValueText;
                    string vecType = initType.Name.EndsWith("2D", StringComparison.Ordinal) ? "float2" : "float3";
                    From(statements[index]);
                    if (init is InvocationExpressionSyntax createCall && createCall.ArgumentList.Arguments.Count >= 2)
                    {
                        Line(depth, $"mut {vecType} {qName}_from = {Expression(createCall.ArgumentList.Arguments[0].Expression)};");
                        Line(depth, $"mut {vecType} {qName}_to = {Expression(createCall.ArgumentList.Arguments[1].Expression)};");
                        string maskExpr = createCall.ArgumentList.Arguments.Count >= 3
                            ? GodotQueryMask(createCall.ArgumentList.Arguments[2].Expression)
                            : "0xFFFFFFFFL";
                        Line(depth, $"mut long {qName}_mask = {maskExpr};");
                        Line(depth, $"mut bool {qName}_areas = false;");
                        return 1;
                    }
                    if (init is ObjectCreationExpressionSyntax objCreate)
                    {
                        string fromE = vecType == "float2" ? "float2(0, 0)" : "float3(0, 0, 0)";
                        string toE = fromE, maskE = "0xFFFFFFFFL", areasE = "false";
                        if (objCreate.Initializer != null)
                        {
                            foreach (var item in objCreate.Initializer.Expressions.OfType<AssignmentExpressionSyntax>())
                            {
                                switch (item.Left.ToString())
                                {
                                    case "From": fromE = Expression(item.Right); break;
                                    case "To": toE = Expression(item.Right); break;
                                    case "CollisionMask": maskE = GodotQueryMask(item.Right); break;
                                    case "CollideWithAreas": areasE = Expression(item.Right); break;
                                }
                            }
                        }
                        Line(depth, $"mut {vecType} {qName}_from = {fromE};");
                        Line(depth, $"mut {vecType} {qName}_to = {toE};");
                        Line(depth, $"mut long {qName}_mask = {maskE};");
                        Line(depth, $"mut bool {qName}_areas = {areasE};");
                        return 1;
                    }
                }

                // `var query = new PhysicsShapeQueryParameters3D { Shape = ..., Transform = ..., CollisionMask = ... };`
                if (initType != null && IsGodot(initType) && initType.Name is "PhysicsShapeQueryParameters3D" or "PhysicsShapeQueryParameters2D")
                {
                    string qName = varDecl.Identifier.ValueText;
                    bool is2d = initType.Name.EndsWith("2D", StringComparison.Ordinal);
                    string posE = is2d ? "float2(0, 0)" : "float3(0, 0, 0)";
                    string rotE = is2d ? "0.0" : "quaternion.identity";
                    string maskE = "0xFFFFFFFFL";
                    string areasE = "false";
                    string motionE = null;
                    if (init is ObjectCreationExpressionSyntax objCreate && objCreate.Initializer != null)
                    {
                        foreach (var item in objCreate.Initializer.Expressions.OfType<AssignmentExpressionSyntax>())
                        {
                            switch (item.Left.ToString())
                            {
                                case "Shape":
                                    if (varSym != null && GodotShapePurrExpr(item.Right) is string se)
                                        godotShapeQueryShapes[varSym] = se;
                                    break;
                                case "Transform":
                                    (posE, rotE) = GodotTransformParts(item.Right, is2d);
                                    break;
                                case "CollisionMask":
                                    maskE = GodotQueryMask(item.Right);
                                    break;
                                case "CollideWithAreas":
                                    areasE = Expression(item.Right);
                                    break;
                                case "Motion":
                                    motionE = Expression(item.Right);
                                    break;
                                case "Exclude":
                                    if (varSym != null && GodotExcludesSelf(item.Right))
                                        godotShapeQueryExcludesSelf.Add(varSym);
                                    break;
                            }
                        }
                    }
                    From(statements[index]);
                    Line(depth, $"mut {(is2d ? "float2" : "float3")} {qName}_pos = {posE};");
                    Line(depth, $"mut {(is2d ? "float" : "quaternion")} {qName}_rot = {rotE};");
                    Line(depth, $"mut long {qName}_mask = {maskE};");
                    Line(depth, $"mut bool {qName}_areas = {areasE};");
                    if (GodotCastsMotion(varSym))
                        Line(depth, $"mut {(is2d ? "float2" : "float3")} {qName}_motion = {motionE ?? (is2d ? "float2(0, 0)" : "float3(0, 0, 0)")};");
                    return 1;
                }

                // `var hit = space.IntersectRay(query);` (or `Simulated.Rewind3D().IntersectRay(query)`)
                if (init is InvocationExpressionSyntax rayCall && model.GetSymbolInfo(rayCall).Symbol is IMethodSymbol rm
                    && IsGodot(rm.ContainingType) && rm.Name == "IntersectRay" && rayCall.ArgumentList.Arguments.Count == 1)
                {
                    string hitName = varDecl.Identifier.ValueText;
                    string qArg = Strip(rayCall.ArgumentList.Arguments[0].Expression).ToString();
                    bool is2d = rm.ContainingType.Name.EndsWith("2D", StringComparison.Ordinal);
                    string box = is2d ? "Box2D" : "Box3D";
                    string phys = is2d ? code.Physics2DName : code.PhysicsName;
                    bool isRewind = rayCall.Expression is MemberAccessExpressionSyntax ma && IsGodotRewindSpace(ma.Expression);
                    bool hitIndexed = varSym != null && code.Code != null && code.Code.Under<ElementAccessExpressionSyntax>()
                        .Any(el => Same(model.GetSymbolInfo(Strip(el.Expression)).Symbol, varSym));
                    string filter = $"{box}.QueryFilter {{ category = -1, mask = {qArg}_mask }}";
                    From(statements[index]);
                    if (isRewind)
                    {
                        string rwVar = Fresh("purrRw");
                        code.Taken.Add(rwVar);
                        Line(depth, $"mut bool {hitName}_found = false;");
                        if (hitIndexed)
                            Line(depth, $"mut {box}.RayHit {hitName} = default;");
                        Line(depth, $"if ({phys}.Rewind({code.ViewTimeName}, out var {rwVar}))");
                        Line(depth + 1, $"{hitName}_found = {rwVar}.Raycast({qArg}_from, {qArg}_to, {(hitIndexed ? "out " + hitName : "out _")}, default, {qArg}_areas, {filter});");
                    }
                    else
                    {
                        Line(depth, $"bool {hitName}_found = {phys}.Raycast({qArg}_from, {qArg}_to, {(hitIndexed ? "out var " + hitName : "out _")}, default, {qArg}_areas, {filter});");
                    }
                    return 1;
                }

                // `var f = space.CastMotion(query);`: how far along its Motion the query's shape moves before it meets
                // something, 1 for all the way; Godot's [safe, unsafe] are one fraction (as GDScript's cast_motion)
                if (init is InvocationExpressionSyntax castCall && model.GetSymbolInfo(castCall).Symbol is IMethodSymbol cm
                    && IsGodot(cm.ContainingType) && cm.Name == "CastMotion" && castCall.ArgumentList.Arguments.Count == 1)
                {
                    string castName = varDecl.Identifier.ValueText;
                    var qExpr = Strip(castCall.ArgumentList.Arguments[0].Expression);
                    var qSym = model.GetSymbolInfo(qExpr).Symbol;
                    string qArg = qExpr.ToString();
                    bool is2d = cm.ContainingType.Name.EndsWith("2D", StringComparison.Ordinal);
                    string box = is2d ? "Box2D" : "Box3D";
                    string phys = is2d ? code.Physics2DName : code.PhysicsName;
                    if (!(qSym is ILocalSymbol ql) || !(ql.Type is INamedTypeSymbol qt && qt.Name.StartsWith("PhysicsShapeQueryParameters", StringComparison.Ordinal)))
                    {
                        From(statements[index]);
                        Line(depth, Refused(castCall, $"`CastMotion` needs a query from a local: `var query = new {(is2d ? "PhysicsShapeQueryParameters2D" : "PhysicsShapeQueryParameters3D")} {{ Shape = ..., Transform = GlobalTransform, Motion = ... }};`.") + ";");
                        return 1;
                    }
                    if (!godotShapeQueryShapes.TryGetValue(qSym, out var castShape))
                    {
                        From(statements[index]);
                        Line(depth, Refused(castCall, $"Set the shape of `{qArg}` in this method first, e.g. `{qArg}.Shape = new {(is2d ? "CircleShape2D" : "SphereShape3D")} {{ Radius = 0.5f }};` ({(is2d ? "a rectangle, circle or capsule" : "a box, sphere or capsule")}).") + ";");
                        return 1;
                    }
                    bool excludesSelf = godotShapeQueryExcludesSelf.Contains(qSym) && (is2d ? code.GodotBody2D : code.GodotBody3D) != Access.None;
                    string filter = $"{box}.QueryFilter {{ category = -1, mask = {qArg}_mask }}";
                    code.Taken.Add(castName + "_hit");
                    code.Taken.Add(castName + "_cast");
                    code.Taken.Add(castName + "_fraction");
                    if (varSym != null)
                        godotCastMotions.Add(varSym);
                    string rest = $"{(excludesSelf ? "body" : "default")}, {qArg}_areas{(is2d ? "" : ", true")}, {filter}";
                    From(statements[index]);
                    if (castCall.Expression is MemberAccessExpressionSyntax castOn && IsGodotRewindSpace(castOn.Expression))
                    {
                        // At the owner's view time; where that is too long ago, it moves all the way
                        string rwVar = Fresh("purrRw");
                        code.Taken.Add(rwVar);
                        Line(depth, $"mut bool {castName}_hit = false;");
                        Line(depth, $"mut {box}.RayHit {castName}_cast = default;");
                        Line(depth, $"if ({phys}.Rewind({code.ViewTimeName}, out var {rwVar}))");
                        Line(depth + 1, $"{castName}_hit = {rwVar}.Cast({castShape}, {qArg}_pos, {qArg}_rot, {qArg}_pos + {qArg}_motion, out {castName}_cast, {rest});");
                    }
                    else
                    {
                        Line(depth, $"bool {castName}_hit = {phys}.Cast({castShape}, {qArg}_pos, {qArg}_rot, {qArg}_pos + {qArg}_motion, out var {castName}_cast, {rest});");
                    }
                    Line(depth, $"float {castName}_fraction = {castName}_hit ? {castName}_cast.fraction : 1.0;");
                    return 1;
                }

                // `var hits = space.IntersectShape(query[, maxResults]);`
                if (init is InvocationExpressionSyntax shapeCall && model.GetSymbolInfo(shapeCall).Symbol is IMethodSymbol sm
                    && IsGodot(sm.ContainingType) && sm.Name == "IntersectShape" && shapeCall.ArgumentList.Arguments.Count >= 1)
                {
                    string hitsName = varDecl.Identifier.ValueText;
                    var qExpr = Strip(shapeCall.ArgumentList.Arguments[0].Expression);
                    var qSym = model.GetSymbolInfo(qExpr).Symbol;
                    string qArg = qExpr.ToString();
                    bool is2d = sm.ContainingType.Name.EndsWith("2D", StringComparison.Ordinal);
                    string box = is2d ? "Box2D" : "Box3D";
                    string phys = is2d ? code.Physics2DName : code.PhysicsName;
                    bool isRewind = shapeCall.Expression is MemberAccessExpressionSyntax ma && IsGodotRewindSpace(ma.Expression);
                    string shapePurr = (qSym != null && godotShapeQueryShapes.TryGetValue(qSym, out var foundShape))
                        ? foundShape
                        : (is2d ? "Box2D.Circle { radius = 10.0 }" : "Box3D.Sphere { radius = 0.5 }");
                    string filter = $"{box}.QueryFilter {{ category = -1, mask = {qArg}_mask }}";
                    if (varSym != null)
                        godotOverlapLists.Add(varSym);
                    From(statements[index]);
                    if (isRewind)
                    {
                        string rwVar = Fresh("purrRw");
                        code.Taken.Add(rwVar);
                        Line(depth, $"mut List<Entity> {hitsName} = [];");
                        Line(depth, $"if ({phys}.Rewind({code.ViewTimeName}, out var {rwVar}))");
                        Line(depth + 1, $"{rwVar}.Overlap({shapePurr}, {qArg}_pos, {qArg}_rot, out {hitsName}, {qArg}_areas, {filter});");
                    }
                    else
                    {
                        Line(depth, $"{phys}.Overlap({shapePurr}, {qArg}_pos, {qArg}_rot, out {(qSym != null && godotShapeQueryExcludesSelf.Contains(qSym) ? "mut " : "")}var {hitsName}, {qArg}_areas, {filter});");
                    }
                    // `Exclude = [GetRid()]`: this body is passed by, as GDScript's `exclude = [self]`
                    if (qSym != null && godotShapeQueryExcludesSelf.Contains(qSym))
                        Line(depth, $"{hitsName}.Remove(this);");
                    return 1;
                }
            }
            return 0;
        }

        void EmitGodotIntersectShapeCount(StatementSyntax stmt, InvocationExpressionSyntax shapeCall, IMethodSymbol sm, string assignPrefix, int depth)
        {
            var qExpr = Strip(shapeCall.ArgumentList.Arguments[0].Expression);
            var qSym = model.GetSymbolInfo(qExpr).Symbol;
            string qArg = qExpr.ToString();
            bool is2d = sm.ContainingType.Name.EndsWith("2D", StringComparison.Ordinal);
            string box = is2d ? "Box2D" : "Box3D";
            string phys = is2d ? code.Physics2DName : code.PhysicsName;
            bool isRewind = shapeCall.Expression is MemberAccessExpressionSyntax ma && IsGodotRewindSpace(ma.Expression);
            string shapePurr = (qSym != null && godotShapeQueryShapes.TryGetValue(qSym, out var foundShape))
                ? foundShape
                : (is2d ? "Box2D.Circle { radius = 10.0 }" : "Box3D.Sphere { radius = 0.5 }");
            string filter = $"{box}.QueryFilter {{ category = -1, mask = {qArg}_mask }}";
            string tmp = Fresh("purrOverlap");
            code.Taken.Add(tmp);
            From(stmt);
            if (isRewind)
            {
                string rwVar = Fresh("purrRw");
                code.Taken.Add(rwVar);
                Line(depth, $"mut List<Entity> {tmp} = [];");
                Line(depth, $"if ({phys}.Rewind({code.ViewTimeName}, out var {rwVar}))");
                Line(depth + 1, $"{rwVar}.Overlap({shapePurr}, {qArg}_pos, {qArg}_rot, out {tmp}, {qArg}_areas, {filter});");
            }
            else
            {
                Line(depth, $"{phys}.Overlap({shapePurr}, {qArg}_pos, {qArg}_rot, out {(qSym != null && godotShapeQueryExcludesSelf.Contains(qSym) ? "mut " : "")}var {tmp}, {qArg}_areas, {filter});");
            }
            if (qSym != null && godotShapeQueryExcludesSelf.Contains(qSym))
                Line(depth, $"{tmp}.Remove(this);");
            Line(depth, $"{assignPrefix}{tmp}.count;");
        }
    }
}
