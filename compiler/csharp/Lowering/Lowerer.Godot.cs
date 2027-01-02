// Godot 4 .NET (C#) host mode for purr-cs: host detection, simulated node base classes,
// Godot-specific diagnostics (PGC0001+), and scene/manifest output for the Godot addon (godot/addons/purr).

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using Microsoft.CodeAnalysis;
using Microsoft.CodeAnalysis.CSharp;
using Microsoft.CodeAnalysis.CSharp.Syntax;

namespace PurrNet.Cheetah.CSharp
{
    public enum SimulationHost
    {
        Unity,
        Godot,
    }

    public sealed partial class Lowerer
    {
        readonly SimulationHost host;
        bool IsGodotHost => host == SimulationHost.Godot;

        // Godot simulated node base classes (mirroring Godot's node hierarchy and GDScript bases)
        static readonly Dictionary<string, string> GodotBases = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["SimulatedIdentity"] = "",
            ["SimulatedIdentity2D"] = "",
            ["SimulatedComponent"] = "",
            ["SimulatedRigidBody3D"] = "Dynamic3D",
            ["SimulatedVehicleBody3D"] = "Dynamic3D",
            ["SimulatedStaticBody3D"] = "Static3D",
            ["SimulatedAnimatableBody3D"] = "Kinematic3D",
            ["SimulatedCharacterBody3D"] = "Character3D",
            ["SimulatedArea3D"] = "Area3D",
            ["SimulatedRigidBody2D"] = "Dynamic2D",
            ["SimulatedStaticBody2D"] = "Static2D",
            ["SimulatedAnimatableBody2D"] = "Kinematic2D",
            ["SimulatedCharacterBody2D"] = "Character2D",
            ["SimulatedArea2D"] = "Area2D",
        };

        // Godot node callbacks that stay on this machine (plain C#), never marked [Simulate] or [On<T>]
        static readonly HashSet<string> GodotLifecycleMessages = new HashSet<string>(StringComparer.Ordinal)
        {
            "_Ready", "_Process", "_PhysicsProcess", "_EnterTree", "_ExitTree",
            "_Input", "_UnhandledInput", "_UnhandledKeyInput", "_Notification", "_Draw",
        };

        // Godot physics state detected across the compilation
        bool godotHas3D;
        bool godotHas2D;
        bool godotHasLayers, godotQueriesPick, godotHasBelts;

        public static SimulationHost DetectHost(Compilation compilation)
        {
            if (compilation == null) return SimulationHost.Unity;
            bool hasGodot = compilation.GetTypeByMetadataName("Godot.GodotObject") != null;
            bool hasUnity = compilation.GetTypeByMetadataName("UnityEngine.Object") != null;
            return hasGodot && !hasUnity ? SimulationHost.Godot : SimulationHost.Unity;
        }

        static bool IsGodot(ITypeSymbol type) =>
            type is INamedTypeSymbol n && NamespaceEquals(n.ContainingNamespace, "Godot");

        static bool IsGodotCollections(ITypeSymbol type) =>
            type is INamedTypeSymbol n && NamespaceEquals(n.ContainingNamespace, "Godot.Collections");

        static bool IsGodotNodeBase(ITypeSymbol type) =>
            type is INamedTypeSymbol n
            && NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah")
            && GodotBases.ContainsKey(n.Name);

        static string GodotBodyKind(ITypeSymbol type)
        {
            // A baked deck can be referenced by its native Godot type without a simulated script.
            if (IsGodot(type))
            {
                if (type.Name == "AnimatableBody2D") return "Kinematic2D";
                if (type.Name == "AnimatableBody3D") return "Kinematic3D";
            }
            for (var b = type as INamedTypeSymbol; b != null; b = b.BaseType)
            {
                if (NamespaceEquals(b.ContainingNamespace, "PurrNet.Cheetah")
                    && GodotBases.TryGetValue(b.Name, out var kind))
                    return kind;
            }
            return "";
        }

        static bool IsGodot3DBody(ITypeSymbol type)
        {
            var kind = GodotBodyKind(type);
            return kind == "Dynamic3D" || kind == "Static3D" || kind == "Kinematic3D" || kind == "Character3D" || kind == "Area3D";
        }

        static bool IsGodot2DBody(ITypeSymbol type)
        {
            var kind = GodotBodyKind(type);
            return kind == "Dynamic2D" || kind == "Static2D" || kind == "Kinematic2D" || kind == "Character2D" || kind == "Area2D";
        }

        // Whether a reference of the type names a node with a body: a simulated body's class, or Godot's own (`StaticBody3D`,
        // `CharacterBody2D`), whose place is the body's. A `Node3D` says nothing of one
        static bool HasBody3D(ITypeSymbol type) =>
            IsGodot3DBody(type) || IsGodot(type) && type.Name is "RigidBody3D" or "VehicleBody3D" or "StaticBody3D" or "CharacterBody3D" or "Area3D";

        static bool HasBody2D(ITypeSymbol type) =>
            IsGodot2DBody(type) || IsGodot(type) && type.Name is "RigidBody2D" or "StaticBody2D" or "CharacterBody2D" or "Area2D";

        // A 2D node with no body (SimulatedIdentity2D): its place is its Transform's x and y, its angle the turn about z
        static bool IsGodotFlat(ITypeSymbol type)
        {
            if (GodotBodyKind(type) != "" || HasBody2D(type))
                return false;
            for (var t = type; t != null; t = t.BaseType)
                if (t.Name == "Node2D" && IsGodot(t))
                    return true;
            return false;
        }

        static bool IsGodotCharacter3D(ITypeSymbol type) => GodotBodyKind(type) == "Character3D";
        static bool IsGodotCharacter2D(ITypeSymbol type) => GodotBodyKind(type) == "Character2D";

        static bool IsGodotObject(ITypeSymbol type)
        {
            if (type == null || IsIdentity(type) || IsIdentityBase(type))
                return false;
            for (var t = type; t != null; t = t.BaseType)
                if (t.Name == "GodotObject" && NamespaceEquals(t.ContainingNamespace, "Godot"))
                    return true;
            return false;
        }

        // Godot's own nodes that stand for an entity, and the simulated ones the game's classes derive from
        static bool IsGodotEntityNode(ITypeSymbol type) =>
            IsGodotNodeBase(type) || type is INamedTypeSymbol n && IsGodot(n)
            && (n.Name is "GodotObject" or "Node3D" or "Node2D" or "Node" or "Marker3D" or "Marker2D" or "RayCast3D" or "RayCast2D" or GodotObstacle or GodotRegion or GodotLink or GodotLayer or "CollisionObject3D" or "PhysicsBody3D" or "RigidBody3D" or "VehicleBody3D" or "VehicleWheel3D"
                or "CollisionShape3D" or "CollisionShape2D" or "CollisionPolygon2D" or "AnimatableBody3D" or "StaticBody3D" or "CharacterBody3D" or "Area3D" or "CollisionObject2D" or "PhysicsBody2D"
                or "RigidBody2D" or "AnimatableBody2D" or "StaticBody2D" or "CharacterBody2D" or "Area2D");

        static bool IsGodotOwn(ITypeSymbol type)
        {
            if (type == null || type.SpecialType != SpecialType.None)
                return false;
            switch (type)
            {
                case IArrayTypeSymbol array:
                    return IsGodotOwn(array.ElementType);
                case INamedTypeSymbol named:
                    if (IsIdentity(named) || IsIdentityBase(named) || IsAssetClass(named))
                        return false;
                    if (named.TypeKind == TypeKind.Class && (NamespaceUnder(named.ContainingNamespace, "Godot") || IsGodotObject(named)))
                        return true;
                    var args = named.TypeArguments;
                    for (int i = 0; i < args.Length; i++)
                        if (IsGodotOwn(args[i])) return true;
                    return false;
            }
            return false;
        }

        static bool IsGodotPackedScene(ITypeSymbol type) =>
            type is INamedTypeSymbol n && n.Name == "PackedScene" && IsGodot(n);

        static bool IsGodotTime(INamedTypeSymbol type) =>
            type != null && type.Name == "Time" && IsGodot(type);

        static bool IsGodotInput(INamedTypeSymbol type) =>
            type != null && type.Name == "Input" && IsGodot(type);

        // Only plain code reaches this pass. Native views and simulated helpers read the match directly.
        void GodotPhysicsReads(SyntaxNode body, CachedModel model, IMethodSymbol method)
        {
            foreach (var id in body.Under<IdentifierNameSyntax>())
            {
                string name = id.Identifier.ValueText;
                bool contact = name is "IsOnFloor" or "IsOnWall" or "IsOnCeiling" or "IsOnFloorOnly"
                    or "IsOnWallOnly" or "IsOnCeilingOnly" or "GetFloorNormal" or "GetWallNormal" or "GetPlatformVelocity";
                bool car = GodotSaid.ContainsKey(name) || GodotWheelStates.ContainsKey(name) || name == "GetContactBody";
                bool ray = GodotRayMet.ContainsKey(name);
                bool belt = IsGodotBeltName(name);
                if (!contact && !car && !ray && !belt && !(name is "Velocity" or "LinearVelocity" or "AngularVelocity")) continue;
                ExpressionSyntax access = id;
                ITypeSymbol receiver = method.ContainingType;
                if (id.Parent is MemberAccessExpressionSyntax member && member.Name == id)
                {
                    access = member;
                    receiver = model.GetTypeInfo(member.Expression).Type;
                }
                else if (id.Parent is MemberBindingExpressionSyntax binding)
                {
                    access = binding;
                    var conditional = binding.Ancestors().OfType<ConditionalAccessExpressionSyntax>().FirstOrDefault();
                    if (conditional == null) continue;
                    receiver = model.GetTypeInfo(conditional.Expression).Type;
                }
                var symbol = model.GetSymbolInfo(access).Symbol;
                if (symbol == null || !IsGodot(symbol.ContainingType) || IsWritten(access)) continue;
                if (contact || ray || car && !(symbol is IPropertySymbol) ? !(symbol is IMethodSymbol && access.Parent is InvocationExpressionSyntax)
                            : !(symbol is IPropertySymbol)) continue;
                if (access.Parent is ArgumentSyntax arg && arg.Parent?.Parent is InvocationExpressionSyntax invocation
                    && invocation.Expression is IdentifierNameSyntax op && op.Identifier.ValueText == "nameof") continue;
                var on = (access as MemberAccessExpressionSyntax)?.Expression ?? access.Ancestors().OfType<ConditionalAccessExpressionSyntax>().FirstOrDefault()?.Expression;
                if (ray)
                {
                    if (IsGodotRay(symbol.ContainingType) && GodotRayRead(on, model))
                        Report(id, "PGC0010", $"`{name}` is what Godot's own physics has here, which the match doesn't use. Save the match value in a simulated field in [Simulate] (`Sample = {on}.{name}();`) and read that field here.");
                    continue;
                }
                if (car)
                {
                    if (GodotVehicleRead(name, on, receiver, model))
                        Report(id, "PGC0010", $"`{name}` is what Godot's own physics has here, which the match doesn't use. Save the match value in a simulated field in [Simulate] (`Sample = {(IsGodotWheel(receiver) ? on + "." : "")}{name}{(symbol is IMethodSymbol ? "()" : "")};`) and read that field here.");
                    continue;
                }
                if (belt)
                {
                    if (GodotSetsBelts() && (on == null || on is ThisExpressionSyntax ? IsIdentity(method.ContainingType) : GodotRayRead(on, model)))
                        Report(id, "PGC0010", $"`{name}` is what this machine's node has, not what the match set. Save the match value in a simulated field in [Simulate] (`Sample = {access};`) and read that field here.");
                    continue;
                }
                string kind = GodotBodyKind(receiver);
                if (contact || name == "Velocity" ? !(kind is "Character2D" or "Character3D")
                                                  : !(kind is "Dynamic2D" or "Dynamic3D")) continue;
                string sample = contact ? $"after MoveAndSlide() in [Simulate] (`Sample = {name}();`)"
                                        : $"in [Simulate] (`Sample = {name};`)";
                Report(id, "PGC0010", $"`{name}` reads Godot's local physics here. Save the match value in a simulated field {sample} and read that field here.");
            }
        }

        // Where a simulated node is, how fast it goes, its layers and a car's engine, set by plain code: the match has them,
        // and shows its own on the next frame. GDScript's is PGD0099. A node that plain code
        // made for itself (a preview) is its own to move
        void GodotPlainWrites(SyntaxNode body, CachedModel m, IMethodSymbol method, string name)
        {
            foreach (var target in Writes(body))
            {
                var place = Strip(target);
                if (!(m.GetSymbolInfo(place).Symbol is IPropertySymbol { IsStatic: false } set) || !IsGodot(set.ContainingType)) continue;
                var on = place is MemberAccessExpressionSyntax through ? Strip(through.Expression) : null;
                if (on != null && !(on is ThisExpressionSyntax)
                    && !(m.GetSymbolInfo(on).Symbol is ISymbol held && (held is IFieldSymbol or IPropertySymbol) && !held.IsStatic
                        && (IsIdentity(held.ContainingType) && FieldKind(held) != "local" || held.GetAttributes().Any(a => a.AttributeClass?.Name == "ExportAttribute"))))
                    continue;
                var node = on == null || on is ThisExpressionSyntax ? method.ContainingType : m.GetTypeInfo(on).Type;
                if (!IsIdentity(node) || method.IsStatic && on == null) continue;
                bool state = set.Name is "Position" or "GlobalPosition" or "Rotation" or "GlobalRotation" or "RotationDegrees" or "GlobalRotationDegrees"
                        or "Quaternion" or "Basis" or "GlobalBasis" or "Transform" or "GlobalTransform" or "Scale"
                    || GodotBodyKind(node) != "" && set.Name is "Velocity" or "LinearVelocity" or "AngularVelocity" or "CollisionLayer" or "CollisionMask" or "Monitoring"
                        or "ConstantLinearVelocity" or "ConstantAngularVelocity"
                    || GodotSaid.ContainsKey(set.Name) && IsGodotCar(node);
                if (state)
                    Report(target, "PCS0506", $"`{place}` is the match's, and {(MovedToPlain(method) ? ViewKind(method) : $"`{name}`, which runs on this machine only,")} can't change it. Set it in a [Simulate], [On<T>] or [Command] method."
                        + (GodotSaid.ContainsKey(set.Name) || set.Name.Contains("Velocity") || set.Name == "Monitoring" || set.Name.StartsWith("Collision", StringComparison.Ordinal) ? "" : $" To move only what this machine shows, move a child node of `{(on == null ? "this" : on.ToString())}`."));
            }
        }

        // Whether a reference to a simulated node in plain code is to one of the match's: a simulated field's, one the
        // Inspector sets on a plain class, an event's, one a handler is given or a `foreach` finds. A node the code made for itself (a
        // preview) is that code's own, so a local, a [Local] field and a plain class's field say nothing
        bool OfTheMatch(ExpressionSyntax node, CachedModel m)
        {
            if (!IsIdentity(m.GetTypeInfo(node).Type))
                return false;
            var held = m.GetSymbolInfo(Strip(node)).Symbol;
            switch (held)
            {
                case IFieldSymbol or IPropertySymbol:
                    return !held.IsStatic && (IsIdentity(held.ContainingType) ? FieldKind(held) != "local"
                        : IsMarked(held.ContainingType) || held.GetAttributes().Any(a => a.AttributeClass?.Name == "ExportAttribute"));
                case IParameterSymbol given:
                    return given.ContainingSymbol is IMethodSymbol heard && (MovedToPlain(heard) || IsCalledView(heard));
                case ILocalSymbol local:
                    return local.DeclaringSyntaxReferences.Select(r => r.GetSyntax()).OfType<ForEachStatementSyntax>()
                        .Any(loop => Strip(loop.Expression) is InvocationExpressionSyntax found && CalledName(found) == "FindAll");
            }
            return false;
        }

        // A command that ordinary code calls and the build's interceptors can't name (Generator.GodotCommands.cs)
        void GodotHiddenCommands(SyntaxNode body, CachedModel m)
        {
            if (!IsGodotHost) return;
            foreach (var call in body.Under<InvocationExpressionSyntax>())
            {
                if (m.GetSymbolInfo(call).Symbol is IMethodSymbol command && Generator.IsCommand(command)
                    && Generator.HiddenCommand(command) is string hidden)
                    Report(call, "PGC0008", $"`{command.Name}` can't be sent from here, because `{hidden}` is private or protected. Make `{hidden}` internal or public.");
            }
        }

        // Scans simulated classes in Godot host mode for 2D/3D physics mix (PGC0002), [Rpc] misuse (PGC0005) and a callback
        // that Godot never calls here (PCS0947).
        void GodotPrescan()
        {
            if (!IsGodotHost) return;
            ClassDeclarationSyntax first3D = null, first2D = null;
            foreach (var tree in GameTrees())
            {
                var m = ModelOf(tree);
                foreach (var cls in tree.Declared<ClassDeclarationSyntax>())
                {
                    if (!(m.GetDeclaredSymbol(cls) is INamedTypeSymbol sym) || !IsIdentity(sym))
                        continue;
                    if (IsGodot3DBody(sym))
                    {
                        godotHas3D = true;
                        first3D ??= cls;
                    }
                    else if (IsGodot2DBody(sym))
                    {
                        godotHas2D = true;
                        first2D ??= cls;
                    }
                    foreach (var method in cls.Members.OfType<MethodDeclarationSyntax>())
                    {
                        if (!(m.GetDeclaredSymbol(method) is IMethodSymbol ms)) continue;
                        if (ms.GetAttributes().Any(a => a.AttributeClass?.Name == "RpcAttribute" && IsGodot(a.AttributeClass)))
                        {
                            Report(method.Identifier, "PGC0005",
                                $"`[Rpc]` isn't supported on `{sym.Name}.{ms.Name}`. Use `[Command] public void {ms.Name}([Sender] PlayerID sender = default)`, or `[Command, WithOwnership]`.");
                        }
                        if (ms.IsOverride && ms.Name == "_IntegrateForces" && GodotBodyKind(sym) is "Dynamic3D" or "Dynamic2D" && !Entries.Any(k => Has(ms, k)) && !ForcesMayRun(ms))
                        {
                            Report(method.Identifier, "PCS0947",
                                "`_IntegrateForces` is never called: the match moves this body, not Godot. Put its forces in a method that runs every tick, `[Simulate] void Push()`, and call `ApplyCentralForce()` there.");
                        }
                    }
                }
            }
            if (godotHas3D && godotHas2D && first2D != null)
            {
                Report(first2D.Identifier, "PGC0002",
                    $"A match can't mix 2D and 3D physics. `{first2D.Identifier.ValueText}` uses 2D and `{first3D.Identifier.ValueText}` uses 3D.");
            }
        }

        // Whether the game's own code may run a body's `_IntegrateForces`: it names it, or one that it overrides, or one that may
        // run hands on to it (`base._IntegrateForces(state)`)
        bool ForcesMayRun(IMethodSymbol forces)
        {
            foreach (var tree in GameTrees(forces.Name))
            {
                if (tree.All<LiteralExpressionSyntax>().Any(text => text.Token.ValueText == forces.Name)) // `body.Call("_IntegrateForces", state)`
                    return true;
                var m = ModelOf(tree);
                foreach (var name in m.Named(forces.Name))
                {
                    var named = Definition(m.GetSymbolInfo(name).Symbol);
                    bool runs = !(named is IMethodSymbol { ContainingType.TypeKind: TypeKind.Class }); // `MethodName._IntegrateForces`, or an interface's: any body's
                    if (name.Parent is MemberAccessExpressionSyntax { Expression: BaseExpressionSyntax })
                        runs = Same(named, forces) && !(name.FirstAncestorOrSelf<MethodDeclarationSyntax>() is MethodDeclarationSyntax by && by.Identifier.ValueText == forces.Name
                            && m.GetDeclaredSymbol(by) is IMethodSymbol from && !ForcesMayRun(from));
                    else
                        for (var at = forces; at != null && !runs; at = at.OverriddenMethod?.OriginalDefinition)
                            runs = Same(at, named);
                    if (runs)
                        return true;
                }
            }
            return false;
        }

        // Whether the engine itself calls the method, on this machine alone: one of Unity's messages, or Godot's callbacks
        bool IsHostMessage(IMethodSymbol method) =>
            !method.IsStatic && IsIdentity(method.ContainingType) && (IsGodotHost ? GodotLifecycleMessages : UnityMessages).Contains(method.Name);

        // What to write where a callback of Godot's does what is the simulation's to do. The callback keeps its name and
        // stays Godot's (PGC0001), so what it does moves to a method of its own; null where a [Command] is all there is
        static string InsteadOfGodotMessage(string message)
        {
            switch (message)
            {
                case "_Process":
                case "_PhysicsProcess":
                    return "Do it in a [Simulate] method: `[Simulate] void Tick()`. For player input, use a [Command]";
                case "_Ready":
                case "_EnterTree":
                    return "Do it in an [On<T>] method: `[On<Events.Spawned>] void Begin()`";
                case "_ExitTree":
                    return "Do it in an [On<T>] method: `[On<Events.Destroyed>] void End()`";
            }
            return null;
        }

        // Checks whether a Godot lifecycle method (_Process, _Ready, etc.) was erroneously marked [Simulate] or [On<T>] (PGC0001).
        bool GodotLifecycleMarked(MethodDeclarationSyntax syntax, IMethodSymbol method, string kind)
        {
            if (!IsGodotHost || !GodotLifecycleMessages.Contains(method.Name))
                return false;
            string suggested = kind == "Simulate" ? "[Simulate] void OnTick()" : "[On<Events.EarlySpawned>] void OnEarlySpawned()";
            Report(syntax.Identifier, "PGC0001",
                $"Godot calls `{method.Name}` on this machine, so it can't be `[{kind}]`. Use `{suggested}` instead.");
            return true;
        }

        // Emits Godot-side helper components & functions referenced by lowered Godot C# code (GodotScene,
        // GodotActions, etc.).
        void GodotEmitSupport()
        {
            if (!IsGodotHost) return;
            // (each prefab the build makes of a scene has it at its root: Godot.Prefabs)
            if (prefabs.Count > 0 || godotLoaded.Count > 0)
            {
                helpers["godot component GodotScene"] =
                    "// Which PackedScene an instantiated simulated node stands for (synced by PurrRunner)\n" +
                    "component GodotScene { [Number(\"GodotScene\")] int scene = -1; }\n";
            }
            if (godotQueriesPick) // The bake reads the line (purr_build_csharp.gd, _layers_in_code)
                helpers["godot layers"] = "// A query's mask may leave layer 1 out, so every body has its layer\n// @layers masks\n";
            GodotEmitGround();
        }
    }
}
