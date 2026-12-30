// A Godot node's place in the tree, in simulated C#: `Reparent(parent[, keepGlobalTransform])`, `AddChild(node)` of a
// node that already is one, `GetParent()`/`GetParent<T>()`, `GetChildCount()`, `GetChild(i)`/`GetChild<T>(i)`. The
// match keeps each entity's parent and its children in the order they were given it:
// `entity.SetParent(parent, worldPositionStays)` at the end of the tick, `world.Parent(e)`,
// `world.ChildCount(e)`, `world.Child(e, i)`.
//
// A physics body's place is its body's (Box3D.Body, Box2D.Body), which the match keeps in the world and never under
// a parent: a body moved under a node, or a node under a body, is refused (PGC0007).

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
        static bool IsGodotHierarchyCall(IMethodSymbol method) =>
            IsGodot(method.ContainingType) && method.ContainingType.Name == "Node"
            && method.Name is "Reparent" or "GetParent" or "GetChildCount" or "GetChild" or "AddChild";

        // A node whose place is a physics body's: a simulated body, or Godot's own body or area class.
        static bool IsGodotBodyNode(ITypeSymbol type)
        {
            if (type == null)
                return false;
            if (GodotBodyKind(type) != "")
                return true;
            for (var t = type as INamedTypeSymbol; t != null; t = t.BaseType)
                if (IsGodot(t) && t.Name is "CollisionObject3D" or "CollisionObject2D")
                    return true;
            return false;
        }

        // A node the match keeps as an entity: an identity, or one of Godot's node classes a simulated one is.
        bool IsGodotEntityValue(ExpressionSyntax e)
        {
            var type = model.GetTypeInfo(e).Type;
            return IsIdentity(type) || IsGodotEntityNode(type);
        }

        // Of a local that holds `scene.Instantiate()`: what AddChild of it spawns (Godot.Nodes), not a node moved.
        bool IsInstantiatedLocal(ExpressionSyntax e)
        {
            if (!(model.GetSymbolInfo(Strip(e)).Symbol is ILocalSymbol local))
                return false;
            foreach (var reference in local.DeclaringSyntaxReferences)
                if (reference.GetSyntax() is VariableDeclaratorSyntax v && v.Initializer != null
                    && v.Initializer.Value.DescendantNodesAndSelf().OfType<InvocationExpressionSyntax>()
                        .Any(c => model.GetSymbolInfo(c).Symbol is IMethodSymbol m && IsGodotPackedScene(m.ContainingType) && m.Name == "Instantiate"))
                    return true;
            return false;
        }

        static bool IsGodotComponent(ITypeSymbol type)
        {
            for (; type != null; type = type.BaseType)
                if (type.Name == "SimulatedComponent" && IsGodotNodeBase(type))
                    return true;
            return false;
        }

        // The class of the SimulatedComponent a call is on, null for any other node. In Godot it's a node of its own under
        // the one it adds to, and in the match a part of that one's entity: what asks for its parent has that entity, and
        // what frees it takes that part off. As GDScript's (PurrLowerCtx._component_class)
        INamedTypeSymbol GodotPartOf(ExpressionSyntax receiver)
        {
            var on = receiver == null ? null : Strip(receiver);
            var type = on == null || on is ThisExpressionSyntax || on is BaseExpressionSyntax ? code?.Self?.Type ?? code?.Identity : model.GetTypeInfo(receiver).Type;
            return IsGodotComponent(type) ? type as INamedTypeSymbol : null;
        }

        string GodotPartFreed(InvocationExpressionSyntax call, ExpressionSyntax receiver, string entity, INamedTypeSymbol part) =>
            part.Name == "SimulatedComponent" && IsGodotNodeBase(part)
                ? RefuseAt(call, "PCS0512", $"`{receiver}` is a SimulatedComponent, so which component to remove isn't known. Use its own class: `if ({receiver} is Burning burning) burning.QueueFree();`. To remove the node it's on, use `{receiver}.GetParent().QueueFree()`.")
                : entity + ".Remove(" + ComponentName(part) + RemovedWith(part) + ")";

        // The node one a scene is made into goes under in the match: `AddChild` puts it under the node it's called on,
        // `AddSibling` under what that node is under. null for the world: a physics body is under nothing there, and
        // nothing is under one. A SimulatedComponent has its node's entity, so what is beside it isn't what that is under.
        // As GDScript's (PurrLowerCtx._added_under)
        string GodotAddedUnder(InvocationExpressionSyntax call, IMethodSymbol method, INamedTypeSymbol made)
        {
            var receiver = ReceiverOf(call);
            bool self = SelfEntity(receiver, code);
            var type = self ? (ITypeSymbol)code.Identity : model.GetTypeInfo(receiver).Type;
            if (IsGodotBodyNode(made) || type == null || IsGodotBodyNode(type) || method.Name == "AddSibling" && IsGodotComponent(type) || !(self ? IsIdentity(type) : IsGodotEntityValue(receiver)))
                return null;
            string node = GodotHierarchyEntity(call, receiver, false);
            return method.Name == "AddSibling" ? TheWorld(call) + ".Parent(" + node + ")" : node;
        }

        // The facts of a hierarchy call: the code's own entity is named (it is moved, or what is above or under it is
        // asked of the World); another's is asked of the World.
        void GodotLearnHierarchy(Facts f, InvocationExpressionSyntax call, IMethodSymbol method, bool self)
        {
            if (method.Name == "AddSibling")   // (GodotAddedUnder)
            {
                var made = call.ArgumentList.Arguments.Count > 0 ? f.Model.GetTypeInfo(call.ArgumentList.Arguments[0].Expression).Type : null;
                var of = self ? f.Identity : f.Model.GetTypeInfo(ReceiverOf(call)).Type;
                if (IsGodotBodyNode(made) || IsGodotBodyNode(of) || IsGodotComponent(of))
                    return;
            }
            if (method.Name is "Reparent" or "AddChild")
            {
                if (self)
                    f.Entity = true;
                if (method.Name == "AddChild" && call.ArgumentList.Arguments.Count > 0 && SelfEntity(call.ArgumentList.Arguments[0].Expression, f))
                    f.Entity = true;
                return;
            }
            if (method.Name == "GetParent" && IsGodotComponent(ReceiverOf(call) is ExpressionSyntax on && !(Strip(on) is ThisExpressionSyntax) ? f.Model.GetTypeInfo(on).Type : f.Identity))
                f.Entity |= self; // (GodotPartOf: the node it's on is its own entity)
            else if (self)
                Asks(f, Access.Read);
            else
                f.World = Max(f.World, Access.Read);
        }

        // The entity a hierarchy call is of, as SetParent's child: the code's own is said to be the function's class
        // where it is a plain `self` (Identity.Hierarchy, ChildOf), so purrc knows which entities can be under one.
        string GodotHierarchyEntity(SyntaxNode at, ExpressionSyntax receiver, bool asChild)
        {
            if (SelfEntity(receiver, code))
            {
                string own = OwnEntity(at);
                return asChild && !code.HasThis && code.Self != null && own == code.Own ? "Entity<" + ComponentName(code.Self.Type) + ">(" + own + ")" : own;
            }
            return EntityText(receiver);
        }

        string GodotParentEntity(ExpressionSyntax parent)
        {
            if (IsNull(parent) || Strip(parent).IsKind(SyntaxKind.DefaultLiteralExpression))
                return "default";
            return SelfEntity(parent, code) ? OwnEntity(parent) : EntityText(parent);
        }

        string GodotBodyMoved(SyntaxNode at, string call, string what, ITypeSymbol type) =>
            RefuseAt(at, "PGC0007", $"`{call}` {what}, a `{type?.Name}`. A physics body can't have a parent in simulated code. Move it with `Position` or its velocity, or reparent a `SimulatedIdentity` node instead.");

        // An argument by its parameter's name or its place (`Reparent(p, keepGlobalTransform: false)`)
        static ExpressionSyntax ArgumentFor(InvocationExpressionSyntax call, IMethodSymbol method, string name)
        {
            foreach (var argument in call.ArgumentList.Arguments)
                if (ParameterOf(argument, method)?.Name == name)
                    return argument.Expression;
            return null;
        }

        string GodotHierarchyCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (code == null || !IsGodotHierarchyCall(method))
                return null;
            var receiver = ReceiverOf(call);
            bool self = SelfEntity(receiver, code);
            if (!self && !IsGodotEntityValue(receiver))
                return null;
            var receiverType = self ? (ITypeSymbol)code.Identity : model.GetTypeInfo(receiver).Type;
            var inner = ArgumentFor(call, method, "includeInternal");
            if (inner != null && !Strip(inner).IsKind(SyntaxKind.FalseLiteralExpression))
                return RefuseAt(inner, "PGC0003", $"`{method.Name}` can't include internal children in simulated code. Remove `includeInternal`.");
            var part = GodotPartOf(receiver);
            string on = receiver == null ? "" : receiver + ".";
            if (part != null && method.Name is "GetChildCount" or "GetChild")
                return RefuseAt(call, "PGC0003", $"`{call}` asks for what is under `{part.Name}`, a SimulatedComponent, and the match has no nodes there. For what is under the node it's on, write `{on}GetParent().{call.Expression.ToString().Split('.').Last()}{call.ArgumentList}`.");
            if (part != null && method.Name == "Reparent")
                return RefuseAt(call, "PGC0007", $"`{part.Name}` is a SimulatedComponent, which stays on its node in the match. To move that node, write `{on}GetParent().Reparent{call.ArgumentList}`.");
            switch (method.Name)
            {
                case "GetParent":
                {
                    string above = part != null ? GodotHierarchyEntity(call, receiver, false) : TheWorld(call) + ".Parent(" + GodotHierarchyEntity(call, receiver, false) + ")";
                    // `GetParent<Seat>()`: a reference that says its class, as a field of that type is
                    var typed = method.IsGenericMethod ? method.TypeArguments[0] : null;
                    return typed != null && IsIdentity(typed) ? "Entity<" + ComponentName(typed) + ">(" + above + ")" : above;
                }
                case "GetChildCount":
                    NoteGodotUnder(self);
                    return TheWorld(call) + ".ChildCount(" + GodotHierarchyEntity(call, receiver, false) + ")";
                case "GetChild":
                {
                    NoteGodotUnder(self);
                    string child = TheWorld(call) + ".Child(" + GodotHierarchyEntity(call, receiver, false) + ", " + Expression(ArgumentFor(call, method, "idx")) + ")";
                    var typed = method.IsGenericMethod ? method.TypeArguments[0] : null;
                    return typed != null && IsIdentity(typed) ? "Entity<" + ComponentName(typed) + ">(" + child + ")" : child;
                }
                case "Reparent":
                {
                    var parent = ArgumentFor(call, method, "newParent");
                    var keep = ArgumentFor(call, method, "keepGlobalTransform");
                    if (IsGodotBodyNode(receiverType))
                        return GodotBodyMoved(call, call.ToString(), self ? "moves this node" : $"moves `{receiver}`", receiverType);
                    if (!IsNull(parent) && IsGodotBodyNode(model.GetTypeInfo(parent).Type))
                        return GodotBodyMoved(parent, call.ToString(), $"puts a node under `{parent}`", model.GetTypeInfo(parent).Type);
                    if (!IsNull(parent) && !SelfEntity(parent, code) && !IsGodotEntityValue(parent))
                        return RefuseAt(parent, "PGC0003", $"`{parent}` isn't a simulated node. Reparent under one, like a field of its class, `GetParent()` or `this`, or pass `null`.");
                    GodotLocalPlaceLost(call, receiver, parent, keep);
                    string stays = keep == null || Strip(keep).IsKind(SyntaxKind.TrueLiteralExpression) ? "" : ", " + Expression(keep);
                    return GodotHierarchyEntity(call, receiver, true) + ".SetParent(" + GodotParentEntity(parent) + stays + ")";
                }
                case "AddChild":
                {
                    // `parent.AddChild(node)` of a node the match already has: under `parent`, its own Position kept as
                    // Godot's AddChild keeps it. One a scene was instantiated into is a spawn (Godot.Nodes), said there.
                    var node = ArgumentFor(call, method, "node");
                    if (node == null || IsInstantiatedLocal(node) || IsNull(node) || !(SelfEntity(node, code) || IsGodotEntityValue(node)))
                        return null;
                    var nodeType = SelfEntity(node, code) ? code.Identity : model.GetTypeInfo(node).Type;
                    if (IsGodotBodyNode(nodeType))
                        return GodotBodyMoved(call, call.ToString(), $"moves `{node}`", nodeType);
                    if (IsGodotBodyNode(receiverType))
                        return GodotBodyMoved(call, call.ToString(), $"puts `{node}` under a body", receiverType);
                    string moved = SelfEntity(node, code) ? GodotHierarchyEntity(node, null, true) : EntityText(node);
                    return moved + ".SetParent(" + GodotHierarchyEntity(call, receiver, false) + ", false)";
                }
            }
            return null;
        }

        // The bake makes every node under one whose children are asked an entity (Identity.Children)
        void NoteGodotUnder(bool self)
        {
            if (self && code.Identity != null)
                childrenOwn.Add(code.Identity);
            else
                childrenAny = true;
        }

        // A node's own place under its parent, which `Reparent(parent)` (keepGlobalTransform) works out again when the
        // tick ends from where the node is in the world
        static readonly HashSet<string> GodotLocalPlaces = new HashSet<string>(StringComparer.Ordinal) { "Position", "Quaternion", "Rotation", "RotationDegrees", "Basis" };

        // `Reparent(seat); Position = offset;`: in Godot the node is under `seat` at once, and the line after places it
        // there. In the match it is when the tick ends, and the place in the world Reparent keeps is the one that line
        // gave it under what it was under before: what it wrote would be lost. `Reparent(seat, false)` keeps the local
        // place, which is then the one written. Said of the statements after it in its own block, up to a wait.
        void GodotLocalPlaceLost(InvocationExpressionSyntax call, ExpressionSyntax moved, ExpressionSyntax parent, ExpressionSyntax keep)
        {
            if (keep != null && !Strip(keep).IsKind(SyntaxKind.TrueLiteralExpression) || !(call.Parent is ExpressionStatementSyntax line) || !(line.Parent is BlockSyntax block))
                return;
            bool own = SelfEntity(moved, code);
            var movedSymbol = own ? null : model.GetSymbolInfo(Strip(moved)).Symbol;
            if (!own && movedSymbol == null)
                return;
            foreach (var next in block.Statements.Skip(block.Statements.IndexOf(line) + 1))
            {
                if (next.DescendantNodesAndSelf().Any(n => n is YieldStatementSyntax || n is AwaitExpressionSyntax))
                    return;
                foreach (var written in next.DescendantNodesAndSelf(n => !(n is AnonymousFunctionExpressionSyntax)).OfType<AssignmentExpressionSyntax>())
                {
                    var left = Strip(written.Left);
                    if (!(model.GetSymbolInfo(left).Symbol is IPropertySymbol place) || !IsGodot(place.ContainingType) || !GodotLocalPlaces.Contains(place.Name))
                        continue;
                    var of = left is MemberAccessExpressionSyntax m ? m.Expression : null;
                    if (own ? !SelfEntity(of, code) : of == null || !SymbolEqualityComparer.Default.Equals(model.GetSymbolInfo(Strip(of)).Symbol, movedSymbol))
                        continue;
                    string who = own ? "" : moved + ".";
                    Report(call, "PCS0589", $"`Reparent` keeps the global position, so `{left}` on line {left.GetLocation().GetLineSpan().StartLinePosition.Line + 1} would be lost. Use `{who}Reparent({parent}, false);`.");
                    return;
                }
            }
        }
    }
}
