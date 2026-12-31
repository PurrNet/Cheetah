// Unity's Physics2D queries in simulated code: Raycast, Linecast, the casts and the overlaps, with the RaycastHit2D and
// the Collider2D they give, asked of the Box2D package's world. A method that asks is handed the package's Physics
// singleton, as it is the tick's clock (`Box2D.Physics physics2D`, mut where it sets the gravity), and each query is a
// function written once into the output that does what Unity's does with the package's. A Collider2D is the entity whose
// collider it is, and a RaycastHit2D's transform the entity of the body it hit, as a Transform is (Identity.Objects).
// The 3D's queries are Lowerer.Unity.Physics.Queries.cs, which this follows.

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
        const string LayerMatrix2DSpace = "UnityEngine.LayerMatrix2D";

        // Whether the code reads Physics 2D's Layer Collision Matrix (Unity.Physics.Layers declares it)
        bool layerMatrix2D;

        static bool IsUnityPhysics2D(INamedTypeSymbol type) => type != null && type.Name == "Physics2D" && IsUnity(type);

        static bool IsPurrPhysics2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "PurrPhysics2D" && NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah");

        static bool IsPurrPhysicsScene2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "PurrPhysicsScene2D" && NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah");

        static bool IsRaycastHit2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "RaycastHit2D" && IsUnity(n);

        static bool IsContactFilter2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "ContactFilter2D" && IsUnity(n);

        static bool IsCapsuleDirection2D(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "CapsuleDirection2D" && IsUnity(n);

        // Unity's Collider2D, or one of its kinds
        static bool IsCollider2D(ITypeSymbol type)
        {
            for (var t = type as INamedTypeSymbol; t != null; t = t.BaseType)
                if (t.Name == "Collider2D" && IsUnity(t))
                    return true;
            return false;
        }

        // A Collider or a Collider2D: the entity whose collider it is, either way
        static bool IsAnyCollider(ITypeSymbol type) => IsCollider(type) || IsCollider2D(type);

        // The package's world as C# names it (dev.purrnet.cheetah.generated's), which a method may take itself
        static bool IsBox2DPhysics(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Physics" && n.ContainingNamespace?.Name == "Box2D";

        // The parameter a method that asks Unity's Physics2D is handed, and whether a call passes it
        static string Physics2DParameter(Facts f) => f != null && Physics2DHanded(f) ? (f.Physics2D == Access.Write ? "mut " : "") + "Box2D.Physics " + f.Physics2DName : null;

        static bool Physics2DHanded(Facts callee) => callee.Physics2D != Access.None && callee.Physics2DParameter == null;

        // ---- What a method's facts take of it ----

        // A query reads the package's world, and a setting set changes it. True for any member of Physics2D's: nothing
        // else of it is a fact of the method's
        bool Physics2DFacts(Facts f, ExpressionSyntax node, ISymbol symbol)
        {
            // A touch's members; a collider's `enabled` (.Colliders)
            if (TouchFacts2D(f, symbol) || Collider2DFacts(f, node) || PlatformFacts(f, node))
                return true;
            // A Rigidbody2D's mass or inertia, read or set: its Weight (Unity.Physics2D.Weight)
            if (Weight2DFacts(f, node, symbol))
                return true;
            // IsTouching, IsTouchingLayers, GetContacts (Unity.Physics2D.Touches)
            if (TouchQueryFacts2D(f, node, symbol))
                return true;
            // IgnoreCollision and GetIgnoreCollision: Physics2D's statics, and nothing of the package's world (.Ignored)
            if (IgnoredFacts2D(f, symbol))
                return true;
            // The layer matrix changed or read: Physics2D's statics where the code changes it (.LayerMatrix)
            if (LayerMatrixFacts2D(f, symbol))
                return true;
            // A Rigidbody2D's center of mass read, which Box2D works out (Unity.Physics2D.Points); the body is read as any
            // member of it is
            if (symbol is IPropertySymbol center && IsRigidbody2D(center.ContainingType) && Rigidbody2DCenters.Contains(center.Name) && !IsWritten(node))
                Raise(ref f.Physics2D, Access.Read);
            if (IsPurrPhysics2D(symbol.ContainingType))
            {
                if (symbol is IMethodSymbol rewind && rewind.Name == "Rewind")
                {
                    Raise(ref f.Physics2D, Access.Read);
                    if (rewind.Parameters.Length == 1 && NoDevices(f) == null)
                        f.ViewTime = true;
                }
                return true;
            }
            if (IsPurrPhysicsScene2D(symbol.ContainingType))
                return true;
            if (!symbol.IsStatic || !IsUnityPhysics2D(symbol.ContainingType))
                return false;
            if (symbol is IMethodSymbol method && Physics2DQueries.Contains(method.Name))
            {
                Raise(ref f.Physics2D, Access.Read);
                // One of a depth reads the z of what it met, which the build then keeps of scenery too
                if (node.FirstAncestorOrSelf<InvocationExpressionSyntax>() is InvocationExpressionSyntax call
                    && call.ArgumentList.Arguments.Any(a => ParameterOf(a, method) is IParameterSymbol p && SaysDepth2D(p.Name, a, f.Model)))
                {
                    Raise(ref f.World, Access.Read);
                    everyBody.Add("asksDepth2D");
                }
            }
            else if (symbol is IPropertySymbol property && Physics2DSettings.ContainsKey(property.Name))
                Raise(ref f.Physics2D, IsWritten(node) ? Access.Write : Access.Read);
            return true;
        }

        // ---- Types ----

        const string CapsuleDirectionSaid = "Write the CapsuleDirection2D directly in the query, like `CapsuleDirection2D.Vertical`. It can't be a variable in simulated code.";

        // RaycastHit2D, a Collider2D, a Collision2D and a ContactPoint2D; a list for what a query gives as an array (Lowerer.Types.cs)
        string Physics2DTypeName(INamedTypeSymbol type, SyntaxNode at)
        {
            if (TouchType2D(type) is string touch)
                return touch;
            if (IsColliderDistance2D(type))
                return "Box2D.Separation";
            if (IsRaycastHit2D(type))
                return UnityRaycastHit2D();
            if (IsPurrPhysicsScene2D(type))
                return "Box2D.Query";
            if (IsCollider2D(type))
                return "Entity";
            // ...and a one-way platform's effector, the object's own (Unity.Physics2D.Platform)
            if (IsPlatformEffector2D(type))
                return "Entity";
            // Unity's number for it, as a CapsuleCollider2D keeps it (Unity.Physics.Sizes)
            if (IsCapsuleDirection2D(type))
                return "int";
            // A ContactFilter2D, a value of its own (Unity.Physics2D.Filters)
            if (IsContactFilter2D(type))
                return UnityContactFilter2D();
            // ...and a PhysicsMaterial2D (Unity.Physics2D.Materials)
            if (IsPhysicsMaterial2D(type))
                return Material2DType();
            return null;
        }

        // `new RaycastHit2D()`; a ContactFilter2D or a collider made is refused
        string Physics2DCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (TouchCreation2D(creation, type) is string touch)
                return touch;
            if (ColliderDistance2DCreation(creation, type) is string apart)
                return apart;
            if (ContactFilter2DCreation(creation, type) is string filter)
                return filter;
            if (Material2DCreation(creation, type) is string material)
                return material;
            if (TileValueCreation(creation, type) is string tiles) // (Unity.Tilemaps)
                return tiles;
            if (IsCollider2D(type))
                return RefuseAt(creation, "PCS0533", $"`new {type.Name}()` isn't supported in simulated code. Add the collider to the object in the Inspector.");
            if (!IsRaycastHit2D(type))
                return null;
            if (creation.Initializer != null)
                return RefuseAt(creation.Initializer, "PCS0141", "Set a RaycastHit2D's fields one at a time after creating it.");
            return UnityRaycastHit2D() + " { }";
        }

        // The entity a RaycastHit2D names (that of the body it hit, its `transform`), or a Collider2D (the object whose
        // collider it is): what `hit.transform.position` and `hit.collider.GetComponent<Enemy>()` reach. Null for
        // anything else
        string Physics2DEntityText(ExpressionSyntax e)
        {
            var type = model.GetTypeInfo(e).Type;
            if (IsRaycastHit2D(type))
                return Operand(e) + ".entity";
            if (IsCollider2D(type) && !(model.GetSymbolInfo(e).Symbol is ITypeSymbol))
                return ColliderObject2D(NamedByTest(e) ?? Expression(e));
            return Collision2DEntityText(e);
        }

        // The object a 2D collider is on: its own entity, but a second collider of a kind on an object, which the bake
        // makes an entity of its own under the object's (unity_physics2d.inc), is on the object above it, as Unity's is.
        // A folder's C# has no such entity
        string ColliderObject2D(string collider) =>
            inProject && code != null ? UnityColliderObject2D() + "(" + code.WorldName + ", " + collider + ")" : collider;

        // ---- Members ----

        // What Physics2D has that a game sets, and what it is of the package's world (Box2D.Physics)
        static readonly Dictionary<string, string> Physics2DSettings = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["gravity"] = "gravity", ["bounceThreshold"] = "bounceSpeed",
        };

        const string Unitys2DSolver = "isn't supported in simulated physics. Remove this line.";
        const string Projects2DQueries = "isn't supported in simulated code.";
        const string LayersNotYet2D = "isn't supported in simulated physics. Set the object's layer, and choose what it hits in Project Settings > Physics 2D > Layer Collision Matrix.";
        const string ByDepth2D = "isn't supported in simulated code. Use `Physics2D.OverlapPoint` at the point where the ray crosses z = 0.";

        // ...and each member of Physics2D's, RaycastHit2D's and Collider2D's the simulation has nothing for, with why and
        // what to write
        static readonly Dictionary<string, string> Physics2DRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Physics2D.queriesHitTriggers"] = Projects2DQueries + " Queries always hit triggers.",
            ["Physics2D.queriesStartInColliders"] = Projects2DQueries + " Queries always hit colliders they start in.",
            ["Physics2D.callbacksOnDisable"] = "isn't supported in simulated code. Remove this line.",
            ["Physics2D.reuseCollisionCallbacks"] = "isn't supported in simulated code. Remove this line.",
            ["Physics2D.autoSyncTransforms"] = "isn't needed. The simulation keeps bodies and Transforms in sync.",
            ["Physics2D.simulationLayers"] = "isn't supported. The simulation steps every body each tick.",
            ["Physics2D.angularSleepTolerance"] = Unitys2DSolver + " Set a body's `sleepMode` instead.",
            ["Physics2D.linearSleepTolerance"] = Unitys2DSolver + " Set a body's `sleepMode` instead.",
            ["Physics2D.timeToSleep"] = Unitys2DSolver + " Set a body's `sleepMode` instead.",
            ["Physics2D.baumgarteScale"] = Unitys2DSolver,
            ["Physics2D.baumgarteTOIScale"] = Unitys2DSolver,
            ["Physics2D.contactThreshold"] = Unitys2DSolver,
            ["Physics2D.defaultContactOffset"] = Unitys2DSolver,
            ["Physics2D.maxAngularCorrection"] = Unitys2DSolver,
            ["Physics2D.maxLinearCorrection"] = Unitys2DSolver,
            ["Physics2D.maxRotationSpeed"] = Unitys2DSolver,
            ["Physics2D.maxTranslationSpeed"] = Unitys2DSolver,
            ["Physics2D.positionIterations"] = Unitys2DSolver,
            ["Physics2D.velocityIterations"] = Unitys2DSolver,
            ["Physics2D.maxSubStepCount"] = Unitys2DSolver,
            ["Physics2D.minSubStepFPS"] = Unitys2DSolver,
            ["Physics2D.useSubStepContacts"] = Unitys2DSolver,
            ["Physics2D.useSubStepping"] = Unitys2DSolver,
            ["Physics2D.Simulate"] = "isn't supported. The simulation steps its own physics every tick.",
            ["Physics2D.SyncTransforms"] = "isn't needed. The simulation keeps bodies and Transforms in sync.",
            ["Physics2D.GetRayIntersection"] = ByDepth2D,
            ["Physics2D.GetRayIntersectionAll"] = ByDepth2D,
            ["Physics2D.GetRayIntersectionNonAlloc"] = ByDepth2D,
            ["RaycastHit2D.CompareTo"] = "isn't supported in simulated code. Compare `a.fraction` with `b.fraction`.",
            ["Collider2D.density"] = "can't be used in simulated code yet. Set it in the Inspector.",
            ["Collider2D.shapeCount"] = "isn't supported in simulated code yet.",
            ["Collider2D.localToWorldMatrix"] = "isn't supported in simulated code. Use the position and rotation of `collider.transform`.",
            // A composite's merging is baked from the Inspector and the editor's export of its shapes
            ["Collider2D.compositeCapable"] = "isn't supported in simulated code. Set the collider's Composite Operation in the Inspector.",
            ["Collider2D.compositeOrder"] = "isn't supported in simulated code. Set it in the Inspector.",
            ["Collider2D.usedByComposite"] = "isn't supported in simulated code. Set the collider's Composite Operation in the Inspector.",
            ["Collider2D.usedByEffector"] = "isn't supported in simulated code yet.",
            ["Collider2D.callbackLayers"] = LayersNotYet2D,
            ["Collider2D.contactCaptureLayers"] = LayersNotYet2D,
            ["Collider2D.contactMask"] = LayersNotYet2D,
            ["Collider2D.excludeLayers"] = LayersNotYet2D,
            ["Collider2D.includeLayers"] = LayersNotYet2D,
            ["Collider2D.forceReceiveLayers"] = LayersNotYet2D,
            ["Collider2D.forceSendLayers"] = LayersNotYet2D,
            ["Collider2D.layerOverridePriority"] = LayersNotYet2D,
            ["Collider2D.CanContact"] = "isn't supported in simulated code yet. Use `Physics2D.GetIgnoreLayerCollision(layerA, layerB)` or `collider.IsTouching(other)`.",
            ["Collider2D.CreateMesh"] = "isn't supported in simulated code. Call it in a [View] method or other plain C#.",
            ["Collider2D.GetShapeHash"] = "isn't supported in simulated code.",
            ["Collider2D..ctor"] = "can't be created in simulated code. Add the collider to the object in the Inspector.",
        };

        // The queries, which lower to the package's
        static readonly HashSet<string> Physics2DQueries = new HashSet<string>(StringComparer.Ordinal)
        {
            "Raycast", "RaycastAll", "RaycastNonAlloc", "Linecast", "LinecastAll", "LinecastNonAlloc", "CircleCast", "CircleCastAll", "CircleCastNonAlloc",
            "BoxCast", "BoxCastAll", "BoxCastNonAlloc", "CapsuleCast", "CapsuleCastAll", "CapsuleCastNonAlloc", "OverlapPoint", "OverlapPointAll",
            "OverlapPointNonAlloc", "OverlapCircle", "OverlapCircleAll", "OverlapCircleNonAlloc", "OverlapBox", "OverlapBoxAll", "OverlapBoxNonAlloc",
            "OverlapArea", "OverlapAreaAll", "OverlapAreaNonAlloc", "OverlapCapsule", "OverlapCapsuleAll", "OverlapCapsuleNonAlloc",
        };

        // The members of RaycastHit2D that are fields of the simulation's
        static readonly HashSet<string> Physics2DFields = new HashSet<string>(StringComparer.Ordinal)
        {
            "RaycastHit2D.point", "RaycastHit2D.normal", "RaycastHit2D.centroid", "RaycastHit2D.distance", "RaycastHit2D.fraction",
        };

        // A member of Physics2D's (Physics2D.gravity), RaycastHit2D's (hit.point), a Collider2D's or a ContactFilter2D's,
        // read or set. Null for any other
        string Physics2DMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            // A filter's parts (Unity.Physics2D.Filters)
            if (ContactFilter2DMember(m, symbol) is string filter)
                return filter;
            if (TouchMember2D(m, symbol) is string touch)
                return touch;
            if (ColliderDistance2DMember(m, symbol) is string apart)
                return apart;
            // A collider's `enabled` (Unity.Physics2D.Colliders)
            if (Collider2DMember(m) is string enabled)
                return enabled;
            // A one-way platform's offset (Unity.Physics2D.Platform)
            if (PlatformMember(m) is string platform)
                return platform;
            // A material's parts, and a collider's material and offset (Unity.Physics2D.Materials)
            if (Material2DMember(m, symbol) is string material)
                return material;
            if (Collider2DShapeRead(m) is string shaped)
                return shaped;
            var owner = symbol.ContainingType;
            if (!IsUnityPhysics2D(owner) && !IsRaycastHit2D(owner) && !(IsCollider2D(owner) && owner.Name == "Collider2D"))
                return null;
            string key = owner.Name + "." + symbol.Name;
            if (Physics2DRefused.TryGetValue(key, out var why))
                return RefuseAt(m, "PCS0533", $"`{key}` {why}");
            if (symbol is IFieldSymbol constant && constant.HasConstantValue)
                return Convert.ToString(constant.ConstantValue, System.Globalization.CultureInfo.InvariantCulture);
            if (IsUnityPhysics2D(owner))
            {
                if (!Physics2DSettings.TryGetValue(symbol.Name, out var setting))
                    return RefuseAt(m, "PCS0533", $"`{key}` has no simulated version.");
                if (code == null)
                    return RefuseAt(m, "PCS0521", $"`{key}` can't be used here. Use it inside a method, not in a property, operator or constant.");
                return code.Physics2DName + "." + setting;
            }
            string on = Operand(m.Expression);
            if (Physics2DFields.Contains(key))
                return on + "." + symbol.Name;
            switch (key)
            {
                case "RaycastHit2D.transform":
                    return on + ".entity";
                case "RaycastHit2D.collider":
                    return on + ".part";
            }
            return RefuseAt(m, "PCS0533", $"`{key}` has no simulated version.");
        }

        // ---- Calls ----

        // A call of Physics2D's, RaycastHit2D's or a Collider2D's. Null for any other
        string Physics2DCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            string written = Physics2DCallWritten(call, method);
            // A Collider2D a query gives, where C# tests it as a bool by Unity's object's own conversion (`grounded =
            // Physics2D.OverlapCircle(...)`, `if (Physics2D.OverlapPoint(p))`): the entity it gives, tested
            if (written != null && written != "default" && IsCollider2D(method.ReturnType) && model.GetTypeInfo(call).ConvertedType?.SpecialType == SpecialType.System_Boolean)
                return "(" + written + " != default)";
            return written;
        }

        string Physics2DCallWritten(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (TouchCall2D(call, method) is string touch)
                return touch;
            // IsTouching, IsTouchingLayers, GetContacts of a Collider2D and Physics2D (Unity.Physics2D.Touches)
            if (TouchQuery2D(call, method) is string touched)
                return touched;
            // A ContactFilter2D's own (Unity.Physics2D.Filters)
            if (ContactFilter2DCall(call, method) is string filter)
                return filter;
            var owner = method.ContainingType;
            if (IsPurrPhysics2D(owner) && method.Name == "Rewind")
            {
                if (code == null)
                    return RefuseAt(call, "PCS0521", "`PurrPhysics2D.Rewind` can't be called here. Call it inside a method, not in a property, operator or constant.");
                var args = call.ArgumentList.Arguments;
                if (args.Count == 1)
                {
                    if (NoDevices(code) != null)
                        return RefuseAt(call, "PCS0533", "`PurrPhysics2D.Rewind(out ...)` needs the owner's view time. Call it in a [Simulate] or [On<T>] method, or pass a `ViewTime`.");
                    return code.Physics2DName + ".Rewind(" + code.ViewTimeName + ", out " + Expression(args[0].Expression) + ")";
                }
                if (args.Count == 2)
                    return code.Physics2DName + ".Rewind(" + Expression(args[0].Expression) + ", out " + Expression(args[1].Expression) + ")";
                return RefuseAt(call, "PCS0533", "`PurrPhysics2D.Rewind` takes `(out var world)` or `(viewTime, out var world)`.");
            }
            bool rewound = IsPurrPhysicsScene2D(owner);
            if (!IsUnityPhysics2D(owner) && !rewound && !IsRaycastHit2D(owner) && !(IsCollider2D(owner) && owner.Name == "Collider2D"))
                return null;
            string key = owner.Name + "." + method.Name;
            if (!rewound && Physics2DRefused.TryGetValue(key, out var why))
                return RefuseAt(call, "PCS0533", $"`{key}` {why}");
            // The pairs of colliders that never touch, which the match keeps (Unity.Physics2D.Ignored)
            if (!rewound && IgnoredCall2D(call, method) is string ignored)
                return ignored;
            // Physics 2D's Layer Collision Matrix: the project's, which the build declares (Unity.Physics.Layers), or the
            // match's where the code changes it (.LayerMatrix)
            if (!rewound && LayerMatrixCall2D(call, method) is string matrix)
                return matrix;
            if ((!IsUnityPhysics2D(owner) && !rewound) || !Physics2DQueries.Contains(method.Name))
                return RefuseAt(call, "PCS0533", $"`{key}` has no simulated version.");
            bool overlaps = method.Name.StartsWith("Overlap", StringComparison.Ordinal);
            string plain = method.Name.EndsWith("NonAlloc", StringComparison.Ordinal) ? method.Name.Substring(0, method.Name.Length - 8)
                : method.Name.EndsWith("All", StringComparison.Ordinal) ? method.Name.Substring(0, method.Name.Length - 3) : method.Name;
            if (method.Name.EndsWith("NonAlloc", StringComparison.Ordinal))
                return RefuseAt(call, "PCS0533", $"`{key}` isn't supported in simulated code. Use `var found = Physics2D.{plain}All(...);` and `found.Length`.");
            // A ContactFilter2D, or the results in an array or a list the code keeps: the forms Unity 6 asks for
            if (method.Parameters.Any(p => IsContactFilter2D(p.Type) || p.Type is IArrayTypeSymbol || p.Type is INamedTypeSymbol n && n.IsGenericType))
                return RefuseAt(call, "PCS0533", $"`{key}` can't take a ContactFilter2D or a result list in simulated code. Use `Physics2D.{plain}All(..., layerMask)`.");
            if (!rewound && code == null)
                return RefuseAt(call, "PCS0521", $"`{key}` can't be called here. Call it inside a method, not in a property, operator or constant.");
            var given = new Dictionary<string, ArgumentSyntax>(StringComparer.Ordinal);
            foreach (var argument in call.ArgumentList.Arguments)
                if (ParameterOf(argument, method) is IParameterSymbol p)
                    given[p.Name.ToLowerInvariant()] = argument;
            string arg(string name) => given.TryGetValue(name.ToLowerInvariant(), out var a) ? Expression(a.Expression) : null;

            // What every query takes last: how far, of which layers, and of which depths
            string reach = arg("distance") ?? QueryReach;
            string layers = Layers2D(given);
            string physics = rewound ? Expression(ReceiverOf(call)) : code.Physics2DName;
            bool all = method.Name.EndsWith("All", StringComparison.Ordinal);
            // One of some depths alone asks for every collider and keeps those: the first of them, for a single one
            bool deep = given.Any(a => SaysDepth2D(a.Key, a.Value, model));
            string inDepth(string asked) => !deep ? asked
                : (overlaps ? UnityFoundInDepth2D(!all) : UnityHitsInDepth2D(!all)) + "(" + code.WorldName + ", " + asked + ", " + (arg("mindepth") ?? "-" + LargestFloat) + ", " + (arg("maxdepth") ?? LargestFloat) + ")";
            string lying = null;
            if (plain == "CapsuleCast" || plain == "OverlapCapsule")
            {
                var said = given.TryGetValue("capsuledirection", out var d) ? d : given.TryGetValue("direction", out var e) && IsCapsuleDirection2D(model.GetTypeInfo(e.Expression).Type) ? e : null;
                var value = said == null ? default : model.GetConstantValue(said.Expression);
                if (!value.HasValue)
                {
                    RefuseAt(said ?? (SyntaxNode)call, "PCS0533", CapsuleDirectionSaid);
                    return "default";
                }
                lying = Convert.ToInt32(value.Value) == 1 ? "true" : "false";
            }
            string name = "Unity" + plain + (all || deep ? "All" : "") + "2D";
            switch (plain)
            {
                case "Raycast":
                    return inDepth(UnityQuery2D(name, rewound) + "(" + physics + ", " + arg("origin") + ", " + arg("direction") + ", " + reach + ", " + layers + ")");
                case "Linecast":
                    return inDepth(UnityQuery2D(name, rewound) + "(" + physics + ", " + arg("start") + ", " + arg("end") + ", " + layers + ")");
                case "CircleCast":
                    return inDepth(UnityQuery2D(name, rewound) + "(" + physics + ", " + arg("origin") + ", " + arg("radius") + ", " + arg("direction") + ", " + reach + ", " + layers + ")");
                case "BoxCast":
                    return inDepth(UnityQuery2D(name, rewound) + "(" + physics + ", " + arg("origin") + ", " + arg("size") + ", " + arg("angle") + ", " + arg("direction") + ", " + reach + ", " + layers + ")");
                case "CapsuleCast":
                    return inDepth(UnityQuery2D(name, rewound) + "(" + physics + ", " + arg("origin") + ", " + arg("size") + ", " + lying + ", " + arg("angle") + ", " + arg("direction") + ", " + reach + ", " + layers + ")");
                case "OverlapPoint":
                    return inDepth(UnityQuery2D(name, rewound) + "(" + physics + ", " + arg("point") + ", " + layers + ")");
                case "OverlapCircle":
                    return inDepth(UnityQuery2D(name, rewound) + "(" + physics + ", " + arg("point") + ", " + arg("radius") + ", " + layers + ")");
                case "OverlapBox":
                    return inDepth(UnityQuery2D(name, rewound) + "(" + physics + ", " + arg("point") + ", " + arg("size") + ", " + arg("angle") + ", " + layers + ")");
                case "OverlapArea":
                    return inDepth(UnityQuery2D(name, rewound) + "(" + physics + ", " + arg("pointA") + ", " + arg("pointB") + ", " + layers + ")");
                case "OverlapCapsule":
                    return inDepth(UnityQuery2D(name, rewound) + "(" + physics + ", " + arg("point") + ", " + arg("size") + ", " + lying + ", " + arg("angle") + ", " + layers + ")");
            }
            return RefuseAt(call, "PCS0533", $"`{key}` has no simulated version.");
        }

        // The layers a 2D query is asked of, as the mask the package's filter takes: Unity's default for every 2D query,
        // DefaultRaycastLayers, where the call says none. A LayerMask is its bits, an int (Unity.Physics.Layers)
        string Layers2D(Dictionary<string, ArgumentSyntax> given) =>
            given.TryGetValue("layermask", out var said) ? Expression(said.Expression) : DefaultRaycastLayers;

        // Whether an argument is a query's minDepth or maxDepth, which choose colliders by their object's z, and says other
        // than Unity's default (no limit that way)
        static bool SaysDepth2D(string parameter, ArgumentSyntax said, SemanticModel model)
        {
            bool least = parameter.Equals("minDepth", StringComparison.OrdinalIgnoreCase);
            if (!least && !parameter.Equals("maxDepth", StringComparison.OrdinalIgnoreCase))
                return false;
            float otherwise = least ? float.NegativeInfinity : float.PositiveInfinity;
            var value = model.GetConstantValue(said.Expression);
            return !(value.HasValue && (value.Value is float f && f == otherwise || value.Value is double d && d == otherwise));
        }

        // The hits of a query that are of colliders between two depths, or the first of them alone
        string UnityHitsInDepth2D(bool first)
        {
            UnityRaycastHit2D();
            UnityInDepth2D();
            return first
                ? Use("UnityHitInDepth2D",
                    "// The first of a 2D query's hits on a collider between two depths, or none.\n" +
                    "UnityRaycastHit2D UnityHitInDepth2D(World world, List<UnityRaycastHit2D> hits, float least, float most)\n" +
                    "{\n" +
                    "    foreach (var each in hits)\n" +
                    "    {\n" +
                    "        if (UnityInDepth2D(world, each.part, least, most)) return each;\n" +
                    "    }\n" +
                    "    return default;\n" +
                    "}\n")
                : Use("UnityHitsInDepth2D",
                    "// Those of a 2D query's hits on a collider between two depths.\n" +
                    "List<UnityRaycastHit2D> UnityHitsInDepth2D(World world, List<UnityRaycastHit2D> hits, float least, float most)\n" +
                    "{\n" +
                    "    mut List<UnityRaycastHit2D> kept = [];\n" +
                    "    foreach (var each in hits)\n" +
                    "    {\n" +
                    "        if (UnityInDepth2D(world, each.part, least, most)) kept.Add(each);\n" +
                    "    }\n" +
                    "    return kept;\n" +
                    "}\n");
        }

        // ...and the colliders an overlap found
        string UnityFoundInDepth2D(bool first)
        {
            UnityInDepth2D();
            return first
                ? Use("UnityFirstInDepth2D",
                    "// The first of the colliders a 2D overlap found between two depths, or none.\n" +
                    "Entity UnityFirstInDepth2D(World world, List<Entity> found, float least, float most)\n" +
                    "{\n" +
                    "    foreach (var each in found)\n" +
                    "    {\n" +
                    "        if (UnityInDepth2D(world, each, least, most)) return each;\n" +
                    "    }\n" +
                    "    return default;\n" +
                    "}\n")
                : Use("UnityFoundInDepth2D",
                    "// Those of the colliders a 2D overlap found between two depths.\n" +
                    "List<Entity> UnityFoundInDepth2D(World world, List<Entity> found, float least, float most)\n" +
                    "{\n" +
                    "    mut List<Entity> kept = [];\n" +
                    "    foreach (var each in found)\n" +
                    "    {\n" +
                    "        if (UnityInDepth2D(world, each, least, most)) kept.Add(each);\n" +
                    "    }\n" +
                    "    return kept;\n" +
                    "}\n");
        }

        // A collider's depth is its object's z in the world, 0 for scenery the build gave no Transform (which off z 0 it
        // gives one: the facts' "asksDepth2D"). Both ends are in, and two the wrong way round are swapped, as Unity's are
        string UnityInDepth2D() => Use("UnityInDepth2D",
            "// Whether a collider is between two depths, by its object's z in the world: static scenery the build gave no\n" +
            "// Transform is at 0.\n" +
            "bool UnityInDepth2D(World world, Entity collider, float least, float most)\n" +
            "{\n" +
            "    var on = " + (inProject ? UnityColliderObject2D() + "(world, collider)" : "collider") + ";\n" +
            "    float z = world.Has<Transform>(on) ? world.LocalToWorld(on).c3.z : 0;\n" +
            "    return least > most ? z >= most && z <= least : z >= least && z <= most;\n" +
            "}\n");

        // ---- Helpers, written once into the output ----

        string UnityRaycastHit2D() => UseHit("UnityRaycastHit2D", "RaycastHit2D",
            "// Unity's RaycastHit2D: the entity of the body met (`transform`), that of its collider (`collider`: a part's,\n" +
            "// or the body's own), where, the surface there, where the cast's middle was, how far it went, and how much of\n" +
            "// the way that was.\n" +
            "struct UnityRaycastHit2D\n" +
            "{\n" +
            "    Entity entity;\n" +
            "    Entity part;\n" +
            "    float2 point;\n" +
            "    float2 normal;\n" +
            "    float2 centroid;\n" +
            "    float distance;\n" +
            "    float fraction;\n" +
            "}\n");

        string UnityMet2D()
        {
            UnityRaycastHit2D();
            return Use("UnityMet2D",
                "// Unity's RaycastHit2D as a bool: whether it met a collider.\n" +
                "bool UnityMet2D(UnityRaycastHit2D hit)\n" +
                "{\n" +
                "    return hit.part != default;\n" +
                "}\n");
        }

        string UnityColliderObject2D() => Use("UnityColliderObject2D",
            "// The object a 2D collider of Unity's is on (its `gameObject`, its `transform`, its components): its own entity,\n" +
            "// but for a second collider of a kind on an object, which the build makes an entity of its own under the\n" +
            "// object's, a part of the body that no GameObject shows: its object is the one above it.\n" +
            "Entity UnityColliderObject2D(World world, Entity collider)\n" +
            "{\n" +
            "    if (world.Has<Box2D.Part>(collider) && !world.Has<UnityEngine.Source>(collider)) return world.Parent(collider);\n" +
            "    return collider;\n" +
            "}\n");

        // Where an entity a 2D query met is. Static scenery the build gave no Transform (a 2D collider alone, with nothing
        // under it: unity_physics2d.inc, physics2d_no_transform) is where its body is, as Unity's object is, turned as
        // the body is, with a scale of 1; its z is 0. Anything else is where its Transform puts it.
        string UnityPlace2D() => Use("UnityPlace2D",
            "// Where an entity a 2D query met is, as a matrix: its Transform's, or for static scenery the build gave none,\n" +
            "// its body's place and turn, with a scale of 1.\n" +
            "float4x4 UnityPlace2D(World world, Entity entity)\n" +
            "{\n" +
            "    if (world.Has<Transform>(entity)) return world.LocalToWorld(entity);\n" +
            "    var body = world.Get<Box2D.Body>(entity);\n" +
            "    return float4x4.TRS(float3(body.position.x, body.position.y, 0), quaternion.AxisAngle(float3(0, 0, 1), body.angle), float3(1, 1, 1));\n" +
            "}\n");

        string UnityRotation2D()
        {
            UnityTurn();
            return Use("UnityRotation2D",
                "// The rotation of an entity a 2D query met: its Transform's in the world, or for static scenery the build gave\n" +
                "// none, its body's turn.\n" +
                "quaternion UnityRotation2D(World world, Entity entity)\n" +
                "{\n" +
                "    if (world.Has<Transform>(entity)) return UnityTurn(world.ParentTurn(entity), world.ParentFlips(entity), world.Get<Transform>(entity).localRotation);\n" +
                "    return quaternion.AxisAngle(float3(0, 0, 1), world.Get<Box2D.Body>(entity).angle);\n" +
                "}\n");
        }

        string UnityScale2D()
        {
            UnityTurn();
            UnityLossyScale();
            return Use("UnityScale2D",
                "// The lossyScale of an entity a 2D query met: its Transform's, or 1 for static scenery the build gave none.\n" +
                "float3 UnityScale2D(World world, Entity entity)\n" +
                "{\n" +
                "    if (!world.Has<Transform>(entity)) return float3(1, 1, 1);\n" +
                "    var own = world.Get<Transform>(entity);\n" +
                "    return UnityLossyScale(world.ParentToWorld(entity), UnityTurn(world.ParentTurn(entity), world.ParentFlips(entity), own.localRotation), own.localRotation, own.localScale);\n" +
                "}\n");
        }

        // A query's function, with those it calls (rewound: over a detached Box2D.Query scene)
        string UnityQuery2D(string name, bool rewound = false)
        {
            UnityRaycastHit2D();
            var entry = Query2DHelpers[name];
            if (!rewound || !entry.Code.Contains("Box2D.Physics"))
            {
                foreach (var needed in entry.Needs)
                    UnityQuery2D(needed);
                return Use(name, entry.Code);
            }
            string rewoundName = "UnityRewind" + name.Substring("Unity".Length);
            string body = entry.Code.Replace("Box2D.Physics", "Box2D.Query").Replace(name + "(", rewoundName + "(");
            foreach (var needed in entry.Needs)
            {
                string dep = UnityQuery2D(needed, true);
                if (dep != needed)
                    body = body.Replace(needed + "(", dep + "(");
            }
            return Use(rewoundName, body);
        }

        // A single query of each shape and its All, the same but for what's given
        static string Cast2D(string name, string shape, string parameters, string arguments, string prepare, string doc) =>
            "// Unity's Physics2D." + name + ": the first collider " + doc + ", nearest first in the All.\n" +
            "UnityRaycastHit2D Unity" + name + "2D(Box2D.Physics physics, " + parameters + ", float2 direction, float distance, int layers)\n" +
            "{\n" +
            "    if (!UnityQueryAlong2D(direction, distance, out var along, out var reach)) return default;\n" +
            prepare +
            "    if (!physics.Cast(" + shape + ", origin, " + arguments + ", origin + along * reach, out var met, Box2D.Body { }, true, UnityQueryFilter2D(layers), " + Skin2D + ")) return default;\n" +
            "    return UnityCastHit2D(met, origin, along, reach);\n" +
            "}\n";

        // Unity's 2D queries with the package's. A direction is made one long, and a query along none meets nothing; an
        // endless one reaches 10,000 meters, its fraction of that. Every query meets triggers (the package's sensors), as
        // Unity's do by its default setting (Physics2D.queriesHitTriggers), and a ray or a cast that starts in a collider
        // meets it there, at no distance, as Unity's by its default (Physics2D.queriesStartInColliders): a ray's normal is
        // against the way, a cast's the way out of the collider. What a cast's shape only rests on is passed by along it
        // (packages/box2d/rests.inc). A query's layers are its filter's mask. An overlap gives the entities of
        // the bodies whose colliders it found, each once, in the order the package keeps them, and the single one the
        // first of them.
        static readonly Dictionary<string, (string[] Needs, string Code)> Query2DHelpers = new Dictionary<string, (string[], string)>(StringComparer.Ordinal)
        {
            ["UnityQueryAlong2D"] = (new string[0],
                "// The way a 2D query of Unity's goes and how far, from its direction and its distance: false for one that\n" +
                "// goes nowhere, which meets nothing.\n" +
                "bool UnityQueryAlong2D(float2 direction, float distance, out float2 along, out float reach)\n" +
                "{\n" +
                "    along = float2(0, 0);\n" +
                "    reach = 0;\n" +
                "    float length = Math.Length(direction);\n" +
                "    if (!(length > 1.401298E-45) || !(distance > 0)) return false;\n" +
                "    along = direction / length;\n" +
                "    reach = distance < " + QueryReach + " ? distance : " + QueryReach + ";\n" +
                "    return true;\n" +
                "}\n"),
            ["UnityQueryFilter2D"] = (new string[0],
                "// Unity's layers as the package's filter: a collider is met where its layer's bit is in the mask, which has no bit\n" +
                "// past Unity's 32 (a one-way platform's category has one).\n" +
                "Box2D.QueryFilter UnityQueryFilter2D(int layers)\n" +
                "{\n" +
                "    return Box2D.QueryFilter { category = -1, mask = long(layers) & 0xFFFFFFFFL };\n" +
                "}\n"),
            ["UnityRayHit2D"] = (new string[0],
                "// What the package's ray met as Unity's RaycastHit2D, `reach` the length of the whole way. A ray that starts in a\n" +
                "// collider meets it where it starts, its normal against the way, as Unity's.\n" +
                "UnityRaycastHit2D UnityRayHit2D(Box2D.RayHit met, float2 origin, float2 along, float reach)\n" +
                "{\n" +
                "    mut var hit = UnityRaycastHit2D { entity = met.entity, part = met.part, point = met.point, normal = met.normal, centroid = met.point, distance = met.fraction * reach, fraction = met.fraction };\n" +
                "    if (met.fraction == 0)\n" +
                "    {\n" +
                "        hit.point = origin;\n" +
                "        hit.centroid = origin;\n" +
                "        hit.normal = -along;\n" +
                "    }\n" +
                "    return hit;\n" +
                "}\n"),
            ["UnityCastHit2D"] = (new string[0],
                "// What the package's cast met as Unity's RaycastHit2D: the shape's middle where it met is the centroid. A cast\n" +
                "// that starts in a collider meets it there, its normal the way out of it, as Unity's.\n" +
                "UnityRaycastHit2D UnityCastHit2D(Box2D.RayHit met, float2 origin, float2 along, float reach)\n" +
                "{\n" +
                "    float distance = met.fraction * reach;\n" +
                "    return UnityRaycastHit2D { entity = met.entity, part = met.part, point = met.point, normal = met.normal, centroid = origin + along * distance, distance = distance, fraction = met.fraction };\n" +
                "}\n"),
            ["UnityRayHits2D"] = (new[] { "UnityRayHit2D" },
                "// What an All ray met, nearest first.\n" +
                "List<UnityRaycastHit2D> UnityRayHits2D(List<Box2D.RayHit> met, float2 origin, float2 along, float reach)\n" +
                "{\n" +
                "    mut List<UnityRaycastHit2D> hits = [];\n" +
                "    foreach (var each in met) hits.Add(UnityRayHit2D(each, origin, along, reach));\n" +
                "    return hits;\n" +
                "}\n"),
            ["UnityCastHits2D"] = (new[] { "UnityCastHit2D" },
                "// What an All cast met, nearest first.\n" +
                "List<UnityRaycastHit2D> UnityCastHits2D(List<Box2D.RayHit> met, float2 origin, float2 along, float reach)\n" +
                "{\n" +
                "    mut List<UnityRaycastHit2D> hits = [];\n" +
                "    foreach (var each in met) hits.Add(UnityCastHit2D(each, origin, along, reach));\n" +
                "    return hits;\n" +
                "}\n"),
            ["UnityFirst2D"] = (new string[0],
                "// The first of what an overlap found, or none.\n" +
                "Entity UnityFirst2D(List<Entity> found)\n" +
                "{\n" +
                "    if (found.count == 0) return default;\n" +
                "    return found[0];\n" +
                "}\n"),
            ["UnityCapsule2D"] = (new string[0],
                "// Unity's capsule of a size, standing or lying, as the package's: its ends' circles across its width, and their\n" +
                "// middles apart by what's left of its length. False for one no longer than it's wide, which is a circle of the\n" +
                "// radius.\n" +
                "bool UnityCapsule2D(float2 size, bool lying, out Box2D.Capsule shape)\n" +
                "{\n" +
                "    float radius = (lying ? size.y : size.x) * 0.5;\n" +
                "    float half = (lying ? size.x : size.y) * 0.5 - radius;\n" +
                "    shape = Box2D.Capsule { radius = radius };\n" +
                "    if (!(half > 0)) return false;\n" +
                "    if (lying)\n" +
                "    {\n" +
                "        shape.a = float2(-half, 0);\n" +
                "        shape.b = float2(half, 0);\n" +
                "    }\n" +
                "    else\n" +
                "    {\n" +
                "        shape.a = float2(0, -half);\n" +
                "        shape.b = float2(0, half);\n" +
                "    }\n" +
                "    return true;\n" +
                "}\n"),
            ["UnityRaycast2D"] = (new[] { "UnityQueryAlong2D", "UnityQueryFilter2D", "UnityRayHit2D" },
                "// Unity's Physics2D.Raycast: the first collider a ray meets within `distance`.\n" +
                "UnityRaycastHit2D UnityRaycast2D(Box2D.Physics physics, float2 origin, float2 direction, float distance, int layers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong2D(direction, distance, out var along, out var reach)) return default;\n" +
                "    if (!physics.Raycast(origin, origin + along * reach, out var met, Box2D.Body { }, true, UnityQueryFilter2D(layers))) return default;\n" +
                "    return UnityRayHit2D(met, origin, along, reach);\n" +
                "}\n"),
            ["UnityRaycastAll2D"] = (new[] { "UnityQueryAlong2D", "UnityQueryFilter2D", "UnityRayHits2D" },
                "// Unity's Physics2D.RaycastAll: every collider a ray meets within `distance`, nearest first.\n" +
                "List<UnityRaycastHit2D> UnityRaycastAll2D(Box2D.Physics physics, float2 origin, float2 direction, float distance, int layers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong2D(direction, distance, out var along, out var reach)) return [];\n" +
                "    physics.RaycastAll(origin, origin + along * reach, out var met, true, UnityQueryFilter2D(layers));\n" +
                "    return UnityRayHits2D(met, origin, along, reach);\n" +
                "}\n"),
            ["UnityLinecast2D"] = (new[] { "UnityRaycast2D" },
                "// Unity's Physics2D.Linecast: a ray from `start` that goes as far as `end`.\n" +
                "UnityRaycastHit2D UnityLinecast2D(Box2D.Physics physics, float2 start, float2 end, int layers)\n" +
                "{\n" +
                "    float2 way = end - start;\n" +
                "    return UnityRaycast2D(physics, start, way, Math.Length(way), layers);\n" +
                "}\n"),
            ["UnityLinecastAll2D"] = (new[] { "UnityRaycastAll2D" },
                "// Unity's Physics2D.LinecastAll: every collider a ray from `start` to `end` meets, nearest first.\n" +
                "List<UnityRaycastHit2D> UnityLinecastAll2D(Box2D.Physics physics, float2 start, float2 end, int layers)\n" +
                "{\n" +
                "    float2 way = end - start;\n" +
                "    return UnityRaycastAll2D(physics, start, way, Math.Length(way), layers);\n" +
                "}\n"),
            ["UnityCircleCast2D"] = (new[] { "UnityQueryAlong2D", "UnityQueryFilter2D", "UnityCastHit2D" },
                Cast2D("CircleCast", "Box2D.Circle { radius = radius }", "float2 origin, float radius", "0", "", "a circle meets going `distance` from `origin`")),
            ["UnityCircleCastAll2D"] = (new[] { "UnityQueryAlong2D", "UnityQueryFilter2D", "UnityCastHits2D" },
                "// Unity's Physics2D.CircleCastAll: every collider a circle meets going `distance` from `origin`, nearest first.\n" +
                "List<UnityRaycastHit2D> UnityCircleCastAll2D(Box2D.Physics physics, float2 origin, float radius, float2 direction, float distance, int layers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong2D(direction, distance, out var along, out var reach)) return [];\n" +
                "    physics.CastAll(Box2D.Circle { radius = radius }, origin, 0, origin + along * reach, out var met, true, UnityQueryFilter2D(layers), " + Skin2D + ");\n" +
                "    return UnityCastHits2D(met, origin, along, reach);\n" +
                "}\n"),
            ["UnityBoxCast2D"] = (new[] { "UnityQueryAlong2D", "UnityQueryFilter2D", "UnityCastHit2D" },
                Cast2D("BoxCast", "Box2D.Box { size = size }", "float2 origin, float2 size, float angle", "Math.Radians(angle)", "", "a box turned by `angle` degrees meets going `distance` from `origin`")),
            ["UnityBoxCastAll2D"] = (new[] { "UnityQueryAlong2D", "UnityQueryFilter2D", "UnityCastHits2D" },
                "// Unity's Physics2D.BoxCastAll: every collider a box turned by `angle` degrees meets going `distance`, nearest\n" +
                "// first.\n" +
                "List<UnityRaycastHit2D> UnityBoxCastAll2D(Box2D.Physics physics, float2 origin, float2 size, float angle, float2 direction, float distance, int layers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong2D(direction, distance, out var along, out var reach)) return [];\n" +
                "    physics.CastAll(Box2D.Box { size = size }, origin, Math.Radians(angle), origin + along * reach, out var met, true, UnityQueryFilter2D(layers), " + Skin2D + ");\n" +
                "    return UnityCastHits2D(met, origin, along, reach);\n" +
                "}\n"),
            ["UnityCapsuleCast2D"] = (new[] { "UnityQueryAlong2D", "UnityQueryFilter2D", "UnityCastHit2D", "UnityCapsule2D" },
                "// Unity's Physics2D.CapsuleCast: the first collider a capsule turned by `angle` degrees meets going `distance`.\n" +
                "UnityRaycastHit2D UnityCapsuleCast2D(Box2D.Physics physics, float2 origin, float2 size, bool lying, float angle, float2 direction, float distance, int layers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong2D(direction, distance, out var along, out var reach)) return default;\n" +
                "    var to = origin + along * reach;\n" +
                "    var filter = UnityQueryFilter2D(layers);\n" +
                "    mut Box2D.RayHit met = default;\n" +
                "    if (UnityCapsule2D(size, lying, out var shape))\n" +
                "    {\n" +
                "        if (!physics.Cast(shape, origin, Math.Radians(angle), to, out met, Box2D.Body { }, true, filter, " + Skin2D + ")) return default;\n" +
                "    }\n" +
                "    else if (!physics.Cast(Box2D.Circle { radius = shape.radius }, origin, 0, to, out met, Box2D.Body { }, true, filter, " + Skin2D + ")) return default;\n" +
                "    return UnityCastHit2D(met, origin, along, reach);\n" +
                "}\n"),
            ["UnityCapsuleCastAll2D"] = (new[] { "UnityQueryAlong2D", "UnityQueryFilter2D", "UnityCastHits2D", "UnityCapsule2D" },
                "// Unity's Physics2D.CapsuleCastAll: every collider a capsule turned by `angle` degrees meets going `distance`,\n" +
                "// nearest first.\n" +
                "List<UnityRaycastHit2D> UnityCapsuleCastAll2D(Box2D.Physics physics, float2 origin, float2 size, bool lying, float angle, float2 direction, float distance,\n" +
                "                                              int layers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong2D(direction, distance, out var along, out var reach)) return [];\n" +
                "    var to = origin + along * reach;\n" +
                "    var filter = UnityQueryFilter2D(layers);\n" +
                "    mut List<Box2D.RayHit> met = [];\n" +
                "    if (UnityCapsule2D(size, lying, out var shape)) physics.CastAll(shape, origin, Math.Radians(angle), to, out met, true, filter, " + Skin2D + ");\n" +
                "    else physics.CastAll(Box2D.Circle { radius = shape.radius }, origin, 0, to, out met, true, filter, " + Skin2D + ");\n" +
                "    return UnityCastHits2D(met, origin, along, reach);\n" +
                "}\n"),
            ["UnityOverlapPointAll2D"] = (new[] { "UnityQueryFilter2D" },
                "// Unity's Physics2D.OverlapPointAll: the entities of the colliders a point is in, or on (a child collider's own).\n" +
                "List<Entity> UnityOverlapPointAll2D(Box2D.Physics physics, float2 point, int layers)\n" +
                "{\n" +
                "    physics.OverlapPointParts(point, out var found, true, UnityQueryFilter2D(layers));\n" +
                "    return found;\n" +
                "}\n"),
            ["UnityOverlapPoint2D"] = (new[] { "UnityOverlapPointAll2D", "UnityFirst2D" },
                "// Unity's Physics2D.OverlapPoint: the first of them.\n" +
                "Entity UnityOverlapPoint2D(Box2D.Physics physics, float2 point, int layers)\n" +
                "{\n" +
                "    return UnityFirst2D(UnityOverlapPointAll2D(physics, point, layers));\n" +
                "}\n"),
            ["UnityOverlapCircleAll2D"] = (new[] { "UnityQueryFilter2D" },
                "// Unity's Physics2D.OverlapCircleAll: the entities of the colliders in the circle or touching it.\n" +
                "List<Entity> UnityOverlapCircleAll2D(Box2D.Physics physics, float2 point, float radius, int layers)\n" +
                "{\n" +
                "    physics.OverlapParts(Box2D.Circle { radius = radius }, point, 0, out var found, true, UnityQueryFilter2D(layers));\n" +
                "    return found;\n" +
                "}\n"),
            ["UnityOverlapCircle2D"] = (new[] { "UnityOverlapCircleAll2D", "UnityFirst2D" },
                "// Unity's Physics2D.OverlapCircle: the first of them.\n" +
                "Entity UnityOverlapCircle2D(Box2D.Physics physics, float2 point, float radius, int layers)\n" +
                "{\n" +
                "    return UnityFirst2D(UnityOverlapCircleAll2D(physics, point, radius, layers));\n" +
                "}\n"),
            ["UnityOverlapBoxAll2D"] = (new[] { "UnityQueryFilter2D" },
                "// Unity's Physics2D.OverlapBoxAll: the entities of the colliders in a box turned by `angle`\n" +
                "// degrees, or touching it.\n" +
                "List<Entity> UnityOverlapBoxAll2D(Box2D.Physics physics, float2 point, float2 size, float angle, int layers)\n" +
                "{\n" +
                "    physics.OverlapParts(Box2D.Box { size = size }, point, Math.Radians(angle), out var found, true, UnityQueryFilter2D(layers));\n" +
                "    return found;\n" +
                "}\n"),
            ["UnityOverlapBox2D"] = (new[] { "UnityOverlapBoxAll2D", "UnityFirst2D" },
                "// Unity's Physics2D.OverlapBox: the first of them.\n" +
                "Entity UnityOverlapBox2D(Box2D.Physics physics, float2 point, float2 size, float angle, int layers)\n" +
                "{\n" +
                "    return UnityFirst2D(UnityOverlapBoxAll2D(physics, point, size, angle, layers));\n" +
                "}\n"),
            ["UnityOverlapAreaAll2D"] = (new[] { "UnityQueryFilter2D" },
                "// Unity's Physics2D.OverlapAreaAll: the entities of the colliders in the box of two corners, or\n" +
                "// touching it.\n" +
                "List<Entity> UnityOverlapAreaAll2D(Box2D.Physics physics, float2 pointA, float2 pointB, int layers)\n" +
                "{\n" +
                "    var size = float2(Math.Abs(pointB.x - pointA.x), Math.Abs(pointB.y - pointA.y));\n" +
                "    physics.OverlapParts(Box2D.Box { size = size }, (pointA + pointB) * 0.5, 0, out var found, true, UnityQueryFilter2D(layers));\n" +
                "    return found;\n" +
                "}\n"),
            ["UnityOverlapArea2D"] = (new[] { "UnityOverlapAreaAll2D", "UnityFirst2D" },
                "// Unity's Physics2D.OverlapArea: the first of them.\n" +
                "Entity UnityOverlapArea2D(Box2D.Physics physics, float2 pointA, float2 pointB, int layers)\n" +
                "{\n" +
                "    return UnityFirst2D(UnityOverlapAreaAll2D(physics, pointA, pointB, layers));\n" +
                "}\n"),
            ["UnityOverlapCapsuleAll2D"] = (new[] { "UnityQueryFilter2D", "UnityCapsule2D" },
                "// Unity's Physics2D.OverlapCapsuleAll: the entities of the colliders in a capsule turned by\n" +
                "// `angle` degrees, or touching it.\n" +
                "List<Entity> UnityOverlapCapsuleAll2D(Box2D.Physics physics, float2 point, float2 size, bool lying, float angle, int layers)\n" +
                "{\n" +
                "    var filter = UnityQueryFilter2D(layers);\n" +
                "    mut List<Entity> found = [];\n" +
                "    if (UnityCapsule2D(size, lying, out var shape)) physics.OverlapParts(shape, point, Math.Radians(angle), out found, true, filter);\n" +
                "    else physics.OverlapParts(Box2D.Circle { radius = shape.radius }, point, 0, out found, true, filter);\n" +
                "    return found;\n" +
                "}\n"),
            ["UnityOverlapCapsule2D"] = (new[] { "UnityOverlapCapsuleAll2D", "UnityFirst2D" },
                "// Unity's Physics2D.OverlapCapsule: the first of them.\n" +
                "Entity UnityOverlapCapsule2D(Box2D.Physics physics, float2 point, float2 size, bool lying, float angle, int layers)\n" +
                "{\n" +
                "    return UnityFirst2D(UnityOverlapCapsuleAll2D(physics, point, size, lying, angle, layers));\n" +
                "}\n"),
        };

        // Every public member of the types the 2D queries bring (Physics2D, RaycastHit2D, Collider2D) is mapped or
        // refused with its reason (the coverage, Physics2DCoverage.cs): what a table here names that the types don't
        // have is listed
        public static IReadOnlyList<string> Query2DCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            var named = new HashSet<string>(StringComparer.Ordinal);
            foreach (var typeName in new[] { "Physics2D", "RaycastHit2D", "Collider2D" })
            {
                var type = compilation.GetTypeByMetadataName("UnityEngine." + typeName);
                if (type == null)
                {
                    problems.Add($"UnityEngine.{typeName} isn't referenced");
                    continue;
                }
                foreach (var member in type.GetMembers().Where(m => m.DeclaredAccessibility == Accessibility.Public && !m.IsImplicitlyDeclared))
                    named.Add(typeName + "." + member.Name);
            }
            foreach (var key in Physics2DRefused.Keys.Concat(Physics2DFields).Concat(Physics2DSettings.Keys.Select(k => "Physics2D." + k)).Concat(Physics2DQueries.Select(q => "Physics2D." + q))
                         .Concat(new[] { "Physics2D.GetIgnoreLayerCollision", "Physics2D.GetLayerCollisionMask", "Physics2D.IgnoreLayerCollision", "Physics2D.SetLayerCollisionMask" })
                         .Concat(new[] { "Physics2D", "Collider2D" }.SelectMany(t => Touches2D.Select(n => t + "." + n)))
                         .Concat(new[] { "Collider2D.Overlap", "Collider2D.OverlapCollider", "Physics2D.OverlapCollider" })
                         .Where(k => !named.Contains(k)).OrderBy(k => k, StringComparer.Ordinal))
                problems.Add($"{key} is in the lowering's table, and Unity's has none");
            return problems;
        }
    }
}
