// Unity's Physics queries in simulated code: Raycast, Linecast, the casts, the overlaps and the checks, in every
// overload, with the RaycastHit, the Ray and the Collider they give and take, asked of the Box3D package's world. A
// method that asks is handed the package's Physics singleton, as it is the tick's clock (`Box3D.Physics physics`, mut
// where it sets the gravity), and each query is a function written once into the output that does what Unity's does
// with the package's. A Collider is the entity whose collider it is, and a RaycastHit's transform the entity of the
// body it hit, as a Transform is (Identity.Objects).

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
        // An endless query (Unity's default, Mathf.Infinity) reaches this far: the package's queries go from a point to
        // another, and a point at infinity is none
        const string QueryReach = "10000";

        // Unity's layers: what Physics.DefaultRaycastLayers and AllLayers are
        const string DefaultRaycastLayers = "-5", AllLayers = "-1";

        static bool IsUnityPhysics(INamedTypeSymbol type) => type != null && type.Name == "Physics" && IsUnity(type);

        static bool IsPurrPhysics(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "PurrPhysics" && NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah");

        static bool IsPurrPhysicsScene(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "PurrPhysicsScene" && NamespaceEquals(n.ContainingNamespace, "PurrNet.Cheetah");

        static bool IsRaycastHit(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "RaycastHit" && IsUnity(n);

        static bool IsRay(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Ray" && IsUnity(n);

        // Unity's Collider, or one of its kinds
        static bool IsCollider(ITypeSymbol type)
        {
            for (var t = type as INamedTypeSymbol; t != null; t = t.BaseType)
                if (t.Name == "Collider" && IsUnity(t))
                    return true;
            return false;
        }

        // The package's world as C# names it (dev.purrnet.cheetah.generated's), which a method may take itself
        static bool IsBox3DPhysics(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "Physics" && n.ContainingNamespace?.Name == "Box3D";

        // The parameter a method that asks Unity's Physics is handed, and whether a call passes it
        static string PhysicsParameter(Facts f) => f != null && PhysicsHanded(f) ? (f.Physics == Access.Write ? "mut " : "") + "Box3D.Physics " + f.PhysicsName : null;

        static bool PhysicsHanded(Facts callee) => callee.Physics != Access.None && callee.PhysicsParameter == null;

        // ---- What a method's facts take of it ----

        // A query reads the package's world, and a setting set changes it. True for any member of Physics': nothing
        // else of it is a fact of the method's
        bool PhysicsFacts(Facts f, ExpressionSyntax node, ISymbol symbol)
        {
            if (ColliderSizeFacts(f, node)) // A collider's own size (Unity.Physics.Sizes)
                return true;
            if (TouchFacts(f, symbol) || TouchedFacts(f, symbol) || Physics2DFacts(f, node, symbol))
                return true;
            // A Rigidbody's constraints, read or set: its BodySettings (Unity.Physics.Constraints)
            if (ConstraintsFacts(f, node, symbol))
                return true;
            // A joint's member, read or set (Unity.Physics.Joints.Code)
            if (JointFacts(f, node, symbol) || Joint2DFacts(f, node, symbol))
                return true;
            // An object's layer, read from its entity (Unity.Physics.Layers)
            if (IsLayerProperty(symbol))
            {
                bool set = IsWritten(node);
                Asks(f, set ? Access.Write : Access.Read);
                f.LayerSet |= set;
                return true;
            }
            // A collider turned off and on, or asked whether it is; made a trigger or asked (Unity.Physics.Switch): a
            // sensor is a shape's, so a read holds the object to one too
            if (IsColliderEnabled(symbol) || IsColliderTrigger(symbol))
            {
                bool set = IsWritten(node);
                Asks(f, set ? Access.Write : Access.Read);
                if ((set || IsColliderTrigger(symbol)) && ReceiverOf(node) is ExpressionSyntax switched && !IsControllerEnabled(symbol, switched, f.Model))
                    f.ColliderSwitched |= PartNeeds(f, switched, set ? "switchesEveryCollider" : "collidersApart");
                return true;
            }
            // A Rigidbody's center of mass read, which Box3D works out where code hasn't set it (Unity.Physics.Points); the
            // body is read as any member of it is
            if (symbol is IPropertySymbol center && IsRigidbody(center.ContainingType) && RigidbodyCenters.Contains(center.Name) && !IsWritten(node))
                Raise(ref f.Physics, Access.Read);
            // ...and its top spin, which is the world's where it has none of its own
            if (symbol is IPropertySymbol { Name: "maxAngularVelocity" } top && IsRigidbody(top.ContainingType)
                && !(node.Parent is AssignmentExpressionSyntax given && given.Left == node && given.IsKind(SyntaxKind.SimpleAssignmentExpression)))
                Raise(ref f.Physics, Access.Read);
            if (IsPurrPhysics(symbol.ContainingType))
            {
                if (symbol is IMethodSymbol rewind && rewind.Name == "Rewind")
                {
                    Raise(ref f.Physics, Access.Read);
                    if (rewind.Parameters.Length == 1 && NoDevices(f) == null)
                        f.ViewTime = true;
                }
                return true;
            }
            if (IsPurrPhysicsScene(symbol.ContainingType))
                return true;
            if (!symbol.IsStatic || !IsUnityPhysics(symbol.ContainingType))
                return false;
            if (symbol is IMethodSymbol method && PhysicsQueries.Contains(method.Name))
                Raise(ref f.Physics, Access.Read);
            else if (symbol is IPropertySymbol property && PhysicsSettings.ContainsKey(property.Name))
            {
                Raise(ref f.Physics, IsWritten(node) ? Access.Write : Access.Read);
                if (IsSpinDefault(property) && IsWritten(node))
                {
                    Raise(ref f.World, Access.Write);
                    SpinDefaultBodies(f);
                }
            }
            return true;
        }

        // ---- Types ----

        // RaycastHit, Ray, a Collider; a list for what a query gives as an array
        string PhysicsTypeName(INamedTypeSymbol type, SyntaxNode at)
        {
            if (Physics2DTypeName(type, at) is string physics2D)
                return physics2D;
            // Unity's own body or joint, which the match has none of (Unity.Physics.Own)
            if (UnitysOwn(type) is INamedTypeSymbol unitys)
            {
                OwnTypeRefused(at, unitys);
                return "Entity";
            }
            // A joint is its entity, and its values the simulation's (Unity.Physics.Joints.Code)
            if (JointTypeName(type) is string joint)
                return joint;
            if (Joint2DTypeName(type) is string joint2D)
                return joint2D;
            // What a wheel stands on, and a friction curve of one's (Unity.Physics.Wheels)
            if (WheelTypeName(type) is string wheels)
                return wheels;
            // A Rigidbody kept as a value is a reference to the entity that has the body (Unity.Physics.Kept)
            if (IsKeptBody(type))
                return "Entity<" + ComponentName(type) + ">";
            if (IsRaycastHit(type))
                return UnityRaycastHit();
            if (IsPurrPhysicsScene(type))
                return "Box3D.Query";
            if (IsRay(type))
                return UnityRayType();
            if (IsCollision(type))
                return UnityCollisionType();
            if (IsContactPoint(type))
                return UnityContactPointType();
            if (IsCollider(type))
                return "Entity";
            // A LayerMask is its bits (Unity.Physics.Layers)
            if (IsLayerMask(type))
                return "int";
            if (IsTriggerInteraction(type))
            {
                Report(at, "PCS0533", TriggersSaid);
                return "int";
            }
            return null;
        }

        static bool IsTriggerInteraction(ITypeSymbol type) => type is INamedTypeSymbol n && n.Name == "QueryTriggerInteraction" && IsUnity(n);

        const string TriggersSaid = "Write the QueryTriggerInteraction directly in the query, like `QueryTriggerInteraction.Ignore`. It can't be a variable in simulated code.";

        // `new Ray(origin, direction)`, whose direction Unity makes one long; `new RaycastHit()`
        string PhysicsCreation(BaseObjectCreationExpressionSyntax creation, INamedTypeSymbol type)
        {
            if (TouchCreation(creation, type) is string touch)
                return touch;
            if (TouchedCreation(creation, type) is string touched)
                return touched;
            if (JointCreation(creation, type) is string joint)
                return joint;
            if (Joint2DCreation(creation, type) is string joint2D)
                return joint2D;
            // `new LayerMask()`, no layer (Unity.Physics.Layers)
            if (IsLayerMask(type))
                return creation.Initializer == null ? "0" : RefuseAt(creation.Initializer, "PCS0141", "Set a LayerMask from an int: `LayerMask mask = 1 << 8;`");
            if (Physics2DCreation(creation, type) is string physics2D)
                return physics2D;
            if (WheelCreation(creation, type) is string ofWheel)
                return ofWheel;
            // A CharacterController (Unity.Controller) and a Rigidbody, which the code keeps as a reference to its entity
            // (Unity.Physics.Kept), are made by none
            if (IsCharacterController(type))
                return RefuseAt(creation, "PCS0533", "`new CharacterController()` " + ControllerRefused[".ctor"]);
            if (IsKeptBody(type))
                return RefuseAt(creation, "PCS0533", $"`new {type.Name}()` isn't supported in simulated code. Add the {type.Name} to the object in the Inspector.");
            if (!IsRay(type) && !IsRaycastHit(type) && !IsCollider(type))
                return null;
            var args = creation.ArgumentList?.Arguments ?? default;
            if (IsCollider(type))
                return RefuseAt(creation, "PCS0533", $"`new {type.Name}()` isn't supported in simulated code. Add the collider to the object in the Inspector.");
            if (creation.Initializer != null)
                return RefuseAt(creation.Initializer, "PCS0141", $"Set a {type.Name}'s fields {(IsRay(type) ? "through its constructor: `new Ray(origin, direction)`" : "through its constructor, or one at a time after it")}.");
            if (IsRaycastHit(type))
                return UnityRaycastHit() + " { }";
            if (args.Count != 2)
                return UnityRayType() + " { }";
            return UnityRayType() + " { origin = " + Expression(args[0].Expression) + ", direction = " + UnityNormalized("Vector3") + "(" + Expression(args[1].Expression) + ") }";
        }

        // The entity a RaycastHit names (that of the body it hit, its `transform`), or a Collider (the entity whose
        // collider it is): what `hit.transform.position` and `hit.collider.GetComponent<Enemy>()` reach. Null for
        // anything else (Identity.References, EntityText)
        string PhysicsEntityText(ExpressionSyntax e)
        {
            if (Physics2DEntityText(e) is string physics2D)
                return physics2D;
            // A joint's object (Unity.Physics.Joints.Code)
            if (JointEntityText(e) is string jointed)
                return jointed;
            if (Joint2DEntityText(e) is string jointed2D)
                return jointed2D;
            var type = model.GetTypeInfo(e).Type;
            if (IsRaycastHit(type))
                return Operand(e) + ".entity";
            if (IsCollider(type) && !(model.GetSymbolInfo(e).Symbol is ITypeSymbol))
                return ColliderObject(NamedByTest(e) ?? Expression(e));
            return CollisionEntityText(e);
        }

        // The object a collider is on: its own entity, but in a Unity project a second collider of a kind on an object,
        // which the build makes an entity of its own under the object's (unity_physics.inc, physics_more_part), is on
        // the object above it, as Unity's is. A folder's C# has no such entity
        string ColliderObject(string collider) =>
            inProject && code != null ? UnityColliderObject() + "(" + code.WorldName + ", " + collider + ")" : collider;

        // In a Unity project, what reaches a collider's object (its `gameObject`, `transform`, `GetComponent`,
        // `CompareTag`, `name`) asks the World which object that is (ColliderObject)
        void ColliderObjectFacts(Facts f, ISymbol symbol, ExpressionSyntax receiver)
        {
            if (!inProject || receiver == null || symbol == null || symbol.IsStatic)
                return;
            var owner = symbol.ContainingType;
            if (owner == null || !IsUnity(owner) || owner.Name != "Component" && owner.Name != "Object")
                return;
            if (IsAnyCollider(f.Model.GetTypeInfo(receiver).Type) && !(f.Model.GetSymbolInfo(receiver).Symbol is ITypeSymbol))
                Raise(ref f.World, Access.Read);
        }

        // A Collider (or an array of them) that a query gave: the simulation's, not Unity's object (Identity.Shown,
        // AsksUnity), and one the simulation keeps in a field
        bool IsPhysicsAnswer(ExpressionSyntax e, CachedModel m)
        {
            e = Strip(e);
            var type = m.GetTypeInfo(e).Type;
            if (!IsColliderPart(type) && !(type is IArrayTypeSymbol array && IsAnyCollider(array.ElementType))
                && !(type is INamedTypeSymbol { Name: "List", Arity: 1 } list && IsAnyCollider(list.TypeArguments[0])))
                return false;
            // ...and the array a NonAlloc query fills, and one of it (Unity.Physics.Buffers)
            if (NamesBuffer(e, m))
                return true;
            switch (e)
            {
                case InvocationExpressionSyntax call:
                    return m.GetSymbolInfo(call).Symbol is IMethodSymbol asked && (ApiOf(asked) == Api.GetComponent || SearchesAround(asked) || IsUnityPhysics(asked.ContainingType) || IsUnityPhysics2D(asked.ContainingType)
                        || IsPurrPhysicsScene(asked.ContainingType) || IsPurrPhysicsScene2D(asked.ContainingType));
                case ElementAccessExpressionSyntax element:
                    return IsPhysicsAnswer(element.Expression, m);
                case ConditionalExpressionSyntax either:
                    return (IsNull(either.WhenTrue) || IsPhysicsAnswer(either.WhenTrue, m)) && (IsNull(either.WhenFalse) || IsPhysicsAnswer(either.WhenFalse, m));
                // An array or a list of colliders the code makes for a question to fill (`new Collider2D[8]`, `new
                // List<Collider2D>()`, GetContacts): the simulation's, whose question the lowering maps or refuses in its
                // own words
                case ArrayCreationExpressionSyntax made when made.Initializer == null:
                    return true;
                case BaseObjectCreationExpressionSyntax made when made.Initializer == null && (made.ArgumentList == null || made.ArgumentList.Arguments.Count == 0):
                    return true;
            }
            switch (m.GetSymbolInfo(e).Symbol)
            {
                case IPropertySymbol property:
                    return IsRaycastHit(property.ContainingType) || IsRaycastHit2D(property.ContainingType) || IsWheelHit(property.ContainingType);
                case IFieldSymbol field:
                    return KeptColliderOf(field) != null || HoldsKeptBodies(field.Type) && bodyFields.Contains(field.OriginalDefinition) || TouchedObject(field); // One a class keeps; a touch's `collider`, `thisCollider` (Lowerer.Touches.cs)
                case ILocalSymbol local:
                    switch (local.DeclaringSyntaxReferences.FirstOrDefault()?.GetSyntax())
                    {
                        case ForEachStatementSyntax loop when loop.SyntaxTree == e.SyntaxTree:
                            return IsPhysicsAnswer(loop.Expression, m);
                        case VariableDeclaratorSyntax made when made.Initializer != null && !IsNull(made.Initializer.Value) && made.SyntaxTree == e.SyntaxTree && made.Span.End <= e.SpanStart:
                            return IsPhysicsAnswer(made.Initializer.Value, m);
                    }
                    return !AskedOfUnity(local);
                case IParameterSymbol parameter:
                    return !AskedOfUnity(parameter);
            }
            return false;
        }

        // `hit.collider == null`, `a == b` of two colliders: whether there is one, whether they are one collider (two
        // colliders of one object are two). Null for any other comparison
        string PhysicsCompare(BinaryExpressionSyntax b)
        {
            if (JointCompare(b) is string joint)
                return joint;
            if (Joint2DCompare(b) is string joint2D)
                return joint2D;
            if (!IsColliderPart(model.GetTypeInfo(b.Left).Type) && !IsColliderPart(model.GetTypeInfo(b.Right).Type))
                return null;
            string side(ExpressionSyntax e) => NamesNone(e) ? "default"
                : IsColliderPart(model.GetTypeInfo(e).Type) && !(model.GetSymbolInfo(Strip(e)).Symbol is ITypeSymbol) ? Expression(e)
                : IsColliderPart(model.GetTypeInfo(e).Type) || IsEntityObject(model.GetTypeInfo(e).Type) ? EntityText(e) : null;
            string left = side(b.Left), right = side(b.Right);
            if (left == null || right == null)
                return null;
            // One of an object that was destroyed since is null, as Unity's (Identity.Hierarchy)
            if (NamesNone(b.Left) != NamesNone(b.Right) && code != null)
                return ObjectThere(NamesNone(b.Right) ? b.Left : b.Right, NamesNone(b.Right) ? left : right, b.IsKind(SyntaxKind.NotEqualsExpression));
            return left + " " + b.OperatorToken.Text + " " + right;
        }

        // Whether a joint or a collider is there, for `hinge is null` and `ground is not null`. Null for anything else
        string PhysicsThere(ExpressionSyntax e, bool there)
        {
            var type = model.GetTypeInfo(e).Type;
            if (IsAnyJoint(type))
                return (there ? "" : "!") + (IsJoint2D(type) ? Joint2DThere(Expression(e), e) : JointThere(Expression(e), e));
            return code != null && IsColliderPart(type) ? ObjectThere(e, Expression(e), there) : null;
        }

        // A collider where a bool goes, by Unity's object's own conversion. (What is in parentheses is tested inside them)
        bool ColliderTested(ExpressionSyntax e, TypeInfo info) =>
            info.ConvertedType?.SpecialType == SpecialType.System_Boolean && IsColliderPart(info.Type) && !(e is ParenthesizedExpressionSyntax)
            && !(e is InvocationExpressionSyntax call && model.GetSymbolInfo(call).Symbol is IMethodSymbol asked
                && (IsUnityPhysics2D(asked.ContainingType) || IsPurrPhysicsScene2D(asked.ContainingType)));

        // ---- Members ----

        // What Physics has that a game sets, and what it is of the package's world (Box3D.Physics)
        static readonly Dictionary<string, string> PhysicsSettings = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["gravity"] = "gravity", ["bounceThreshold"] = "bounceSpeed", ["bounceTreshold"] = "bounceSpeed",
            ["defaultMaxAngularSpeed"] = "engineSpinLimit", // (set: SpinDefaultAssignment)
        };

        const string NotTheSimulations = "isn't supported in simulated physics. Remove this line.";
        const string MeshPlace = "isn't supported in simulated code. Use `hit.point` and `hit.normal`.";
        const string OneCollidersLayers = "isn't supported in simulated physics yet. Set the object's layer, and choose what it hits in Project Settings > Physics > Layer Collision Matrix.";
        const string ProjectsTriggers = "isn't supported in simulated code. Pass `QueryTriggerInteraction.Ignore` to queries that should skip triggers.";

        // ...and each member of Physics', RaycastHit's, Ray's and Collider's the simulation has nothing for, with why
        // and what to write
        static readonly Dictionary<string, string> PhysicsRefused = new Dictionary<string, string>(StringComparer.Ordinal)
        {
            ["Physics.queriesHitTriggers"] = ProjectsTriggers,
            ["Physics.queriesHitBackfaces"] = "isn't supported in simulated code. Queries only hit the front of a mesh.",
            ["Physics.sleepThreshold"] = NotTheSimulations,
            ["Physics.defaultContactOffset"] = NotTheSimulations,
            ["Physics.defaultSolverIterations"] = NotTheSimulations,
            ["Physics.defaultSolverVelocityIterations"] = NotTheSimulations,
            ["Physics.solverIterationCount"] = NotTheSimulations,
            ["Physics.solverVelocityIterationCount"] = NotTheSimulations,
            ["Physics.defaultMaxDepenetrationVelocity"] = "isn't supported in simulated physics. Remove this line.",
            ["Physics.improvedPatchFriction"] = NotTheSimulations,
            ["Physics.clothGravity"] = "isn't supported in simulated code. Cloth isn't simulated.",
            ["Physics.interCollisionDistance"] = "isn't supported in simulated code. Cloth isn't simulated.",
            ["Physics.interCollisionStiffness"] = "isn't supported in simulated code. Cloth isn't simulated.",
            ["Physics.interCollisionSettingsToggle"] = "isn't supported in simulated code. Cloth isn't simulated.",
            ["Physics.invokeCollisionCallbacks"] = "isn't supported in simulated code. Remove this line.",
            ["Physics.reuseCollisionCallbacks"] = "isn't supported in simulated code. Remove this line.",
            ["Physics.generateOnTriggerStayEvents"] = "isn't needed in simulated code. Remove this line.",
            ["Physics.autoSimulation"] = "isn't needed. The simulation steps its own physics every tick.",
            ["Physics.autoSyncTransforms"] = "isn't needed. The simulation keeps bodies and Transforms in sync.",
            ["Physics.Simulate"] = "isn't supported. The simulation steps its own physics every tick.",
            ["Physics.SyncTransforms"] = "isn't needed. The simulation keeps bodies and Transforms in sync.",
            ["Physics.BakeMesh"] = "isn't needed. Meshes are prepared when the game builds.",
            ["Physics.IgnoreCollision"] = "isn't supported in simulated code yet. Use layers that don't collide: Project Settings > Physics > Layer Collision Matrix.",
            ["Physics.GetIgnoreCollision"] = "isn't supported in simulated code yet.",
            ["Physics.IgnoreLayerCollision"] = "isn't supported in simulated code yet. Set it in Project Settings > Physics > Layer Collision Matrix.",
            ["Physics.ClosestPoint"] = "isn't supported in simulated code yet.",
            ["Physics.ComputePenetration"] = "isn't supported in simulated code yet. Use `Physics.CheckSphere`, `CheckBox` or `CheckCapsule` to test for an overlap.",
            ["RaycastHit.barycentricCoordinate"] = MeshPlace,
            ["RaycastHit.triangleIndex"] = MeshPlace,
            ["RaycastHit.lightmapCoord"] = "isn't supported in simulated code.",
            ["RaycastHit.textureCoord"] = "isn't supported in simulated code.",
            ["RaycastHit.textureCoord1"] = "isn't supported in simulated code.",
            ["RaycastHit.textureCoord2"] = "isn't supported in simulated code.",
            ["RaycastHit.colliderInstanceID"] = "differs between machines. Use `hit.collider` instead.",
            ["Ray.ToString"] = "isn't supported in simulated code. Use `ray.origin` and `ray.direction`.",
            ["Collider.contactOffset"] = NotTheSimulations,
            ["Collider.hasModifiableContacts"] = "isn't supported in simulated physics. Remove this line.",
            ["Collider.providesContacts"] = "isn't supported in simulated physics. Remove this line.",
            ["Collider.layerOverridePriority"] = OneCollidersLayers,
            ["Collider.includeLayers"] = OneCollidersLayers,
            ["Collider.excludeLayers"] = OneCollidersLayers,
            ["Collider.ClosestPoint"] = "isn't supported in simulated code yet.",
            ["Collider.ClosestPointOnBounds"] = "isn't supported in simulated code yet.",
            ["Collider.Raycast"] = "isn't supported in simulated code yet. Use `Physics.Raycast`.",
            ["Collider..ctor"] = "can't be created in simulated code. Add the collider to the object in the Inspector.",
        };

        // The queries, which lower to the package's
        static readonly HashSet<string> PhysicsQueries = new HashSet<string>(StringComparer.Ordinal)
        {
            "Raycast", "RaycastAll", "RaycastNonAlloc", "Linecast", "SphereCast", "SphereCastAll", "SphereCastNonAlloc", "BoxCast", "BoxCastAll", "BoxCastNonAlloc",
            "CapsuleCast", "CapsuleCastAll", "CapsuleCastNonAlloc", "OverlapSphere", "OverlapSphereNonAlloc", "OverlapBox", "OverlapBoxNonAlloc",
            "OverlapCapsule", "OverlapCapsuleNonAlloc", "CheckSphere", "CheckBox", "CheckCapsule",
        };

        // The members of RaycastHit and Ray that are fields of the simulation's
        static readonly HashSet<string> PhysicsFields = new HashSet<string>(StringComparer.Ordinal)
        {
            "RaycastHit.point", "RaycastHit.normal", "RaycastHit.distance", "Ray.origin", "Ray.direction",
        };

        // A member of Physics' (Physics.gravity), RaycastHit's (hit.point), Ray's (ray.origin) or a Collider's,
        // read or set. Null for any other
        string PhysicsMember(MemberAccessExpressionSyntax m, ISymbol symbol)
        {
            // A 2D joint's member, or a value's of one (Unity.Physics2D.Joints)
            if (Joint2DMember(m, symbol) is string joint2D)
                return joint2D;
            // `collision.body`, Unity's own Rigidbody of what touched: refused (Unity.Physics.Kept)
            if (BodyMember(m, symbol) is string body)
                return body;
            if (TouchMember(m, symbol) is string touch)
                return touch;
            if (LayerMaskMember(m, symbol) is string mask)
                return mask;
            if (ColliderSizeRead(m) is string size) // A collider's own size (Unity.Physics.Sizes)
                return size;
            if (Physics2DMember(m, symbol) is string physics2D)
                return physics2D;
            if (JointMember(m, symbol) is string joint)
                return joint;
            var owner = symbol.ContainingType;
            // A QueryTriggerInteraction a query is handed is read where it's called (Triggers): one lowered is elsewhere
            if (IsTriggerInteraction(owner))
                return RefuseAt(m, "PCS0533", TriggersSaid);
            // A MeshCollider's mesh is the one the editor exported as the game was built,
            // which a step compares by its asset's ID: a mesh code hands it is none the simulation has
            if (IsCollider(owner) && owner.Name == "MeshCollider" && symbol.Name == "sharedMesh")
                return RefuseAt(m, "PCS0533", "`MeshCollider.sharedMesh` can't be used in simulated code. Set the mesh in the Inspector.");
            if (!IsUnityPhysics(owner) && !IsRaycastHit(owner) && !IsRay(owner) && !(IsCollider(owner) && owner.Name == "Collider"))
                return null;
            // A collider turned off and on (Unity.Physics.Switch)
            if (ColliderEnabledMember(m, symbol) is string switched)
                return switched;
            string key = owner.Name + "." + symbol.Name;
            if (PhysicsRefused.TryGetValue(key, out var why))
                return RefuseAt(m, "PCS0533", $"`{key}` {why}");
            if (symbol is IFieldSymbol constant && constant.HasConstantValue)
                return Convert.ToString(constant.ConstantValue, System.Globalization.CultureInfo.InvariantCulture);
            if (IsUnityPhysics(owner))
            {
                if (!PhysicsSettings.TryGetValue(symbol.Name, out var setting))
                    return RefuseAt(m, "PCS0533", $"`{key}` has no simulated version.");
                if (code == null)
                    return RefuseAt(m, "PCS0521", $"`{key}` can't be used here. Use it inside a method, not in a property, operator or constant.");
                if (symbol.Name == "defaultMaxAngularSpeed" && IsWritten(m))
                    return RefuseAt(m, "PCS0533", $"Set `{m}` in its own statement: `{m} = ...;`");
                return code.PhysicsName + "." + setting;
            }
            string on = Operand(m.Expression);
            if (PhysicsFields.Contains(key))
                return on + "." + symbol.Name;
            switch (key)
            {
                case "RaycastHit.transform":
                    return on + ".entity";
                case "RaycastHit.collider":
                    return on + ".part";
            }
            return RefuseAt(m, "PCS0533", $"`{key}` has no simulated version.");
        }

        // `ray.direction = value`, which Unity makes one long. Null for any other assignment
        string PhysicsAssignment(AssignmentExpressionSyntax a)
        {
            if (JointAssignment(a) is string joint)
                return joint;
            if (Joint2DAssignment(a) is string joint2D)
                return joint2D;
            if (SpinDefaultAssignment(a) is string top)
                return top;
            if (Turn2DAssignment(a) is string turns)
                return turns;
            if (!(Strip(a.Left) is MemberAccessExpressionSyntax m) || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property) || !IsRay(property.ContainingType)
                || property.Name != "direction")
                return null;
            if (!a.IsKind(SyntaxKind.SimpleAssignmentExpression))
                return RefuseAt(a, "PCS0533", $"Set all of `{m}` at once: `{m} = ...;`");
            return Operand(m.Expression) + ".direction = " + UnityNormalized("Vector3") + "(" + Expression(a.Right) + ")";
        }

        // `Physics.defaultMaxAngularSpeed = value`, `*= 2`: what the bodies made from here on may spin at, as in Unity, where the
        // ones there are keep theirs. Null for any other assignment
        string SpinDefaultAssignment(AssignmentExpressionSyntax a)
        {
            if (code == null || !(model.GetSymbolInfo(Strip(a.Left)).Symbol is IPropertySymbol property) || !IsSpinDefault(property)
                || !IsStatementOfItsOwn(a) || !a.IsKind(SyntaxKind.SimpleAssignmentExpression) && CompoundOperator(a) == null)
                return null;
            // One made in this method is among the match's bodies once it's done, too late to keep what it was made with
            if (InstantiatesBefore(a))
                return SpinDefaultTooLate(a);
            string value = Expression(a.Right);
            return SetSpinDefault(CompoundOperator(a) is string worked ? code.PhysicsName + ".engineSpinLimit " + worked + " (" + value + ")" : value);
        }

        string SetSpinDefault(string value)
        {
            var bodies = SpinDefaultBodies(code);
            string rows = QueryParameter(bodies);
            return UnityDefaultSpin(rows.Substring(0, rows.Length - bodies.Name.Length) + "rows", bodies.Binding) + "(" + code.WorldName + ", " + code.PhysicsName + ", " + bodies.Name + ", " + value + ")";
        }

        // `Physics.defaultMaxAngularSpeed++;`, `rb.maxAngularVelocity--;`, `Physics2D.maxRotationSpeed++;`, statements of their own: as
        // `+= 1` is. Null for any other
        string SpinStep(ExpressionSyntax step)
        {
            if (!IsStep(step) || !IsStepOfItsOwn(step)
                || !(Strip(step is PrefixUnaryExpressionSyntax pre ? pre.Operand : ((PostfixUnaryExpressionSyntax)step).Operand) is MemberAccessExpressionSyntax m)
                || !(model.GetSymbolInfo(m).Symbol is IPropertySymbol property))
                return null;
            string by = step.IsKind(SyntaxKind.PostIncrementExpression) || step.IsKind(SyntaxKind.PreIncrementExpression) ? " + 1" : " - 1";
            if (IsSpinDefault(property))
                return InstantiatesBefore(step) ? SpinDefaultTooLate(step) : SetSpinDefault(code.PhysicsName + ".engineSpinLimit" + by);
            if (property.Name == "maxRotationSpeed" && IsUnityPhysics2D(property.ContainingType))
                return SetTurn2D(code.Physics2DName + ".engineTurnLimit" + by);
            if (property.Name != "maxAngularVelocity" || !IsRigidbody(property.ContainingType))
                return null;
            string body = RigidbodyOn(m.Expression, m, true);
            return body == null ? "default" : body + ".engineOwnSpinLimit = Math.Abs(" + SpinLimitRead(body) + by + ")";
        }

        string SpinDefaultTooLate(SyntaxNode line) =>
            RefuseAt(line, "PCS0533", "`Physics.defaultMaxAngularSpeed` can't be set after an `Instantiate` in the same method. Set the new body's `maxAngularVelocity` instead.");

        // Whether the method a line is in has made an object by then: above it, or anywhere in a loop around both. One in a branch
        // the line isn't in doesn't count, as it's mostly another tick's (`if (ticks == 1) ... if (ticks == 3) ...`)
        bool InstantiatesBefore(SyntaxNode line)
        {
            var around = line.AncestorsAndSelf().TakeWhile(n => !(n is MemberDeclarationSyntax || n is LocalFunctionStatementSyntax || n is AnonymousFunctionExpressionSyntax)).ToList();
            if (around.Count == 0)
                return false;
            int until = around.Where(n => n is ForStatementSyntax || n is ForEachStatementSyntax || n is WhileStatementSyntax || n is DoStatementSyntax)
                .Select(n => n.Span.End).DefaultIfEmpty(line.SpanStart).Max();
            bool Branches(SyntaxNode n) => n is IfStatementSyntax || n is ElseClauseSyntax || n is SwitchSectionSyntax || n is SwitchExpressionArmSyntax || n is ConditionalExpressionSyntax
                                           || n is CatchClauseSyntax || n is LocalFunctionStatementSyntax || n is AnonymousFunctionExpressionSyntax;
            return around[around.Count - 1].DescendantNodes().OfType<InvocationExpressionSyntax>().Any(call => call.SpanStart < until
                && model.GetSymbolInfo(call).Symbol is IMethodSymbol { Name: "Instantiate" } making && IsUnity(making.ContainingType)
                && !call.Ancestors().TakeWhile(n => !around.Contains(n)).Any(Branches));
        }

        static bool IsSpinDefault(ISymbol symbol) => symbol is IPropertySymbol { Name: "defaultMaxAngularSpeed" } property && IsUnityPhysics(property.ContainingType);

        // The bodies there are as the default is set, the ones that are off too
        FoundQuery SpinDefaultBodies(Facts f) => QueryOf(f, compilation.GetTypeByMetadataName("PurrNet.Cheetah.PurrRigidbody"), null, LeavesOff);

        string UnityDefaultSpin(string rows, string body) => Use("UnityDefaultMaxAngularSpeed",
            "// Unity's Physics.defaultMaxAngularSpeed, set: each body there is keeps what it was made with, and the ones made from here on\n" +
            "// have the new one\n" +
            $"void UnityDefaultMaxAngularSpeed(mut World world, mut Box3D.Physics physics, {rows}, float limit)\n" +
            "{\n" +
            "    foreach (var row in rows)\n" +
            $"        if (!(row.{body}.engineOwnSpinLimit >= 0))\n" +
            "            world.Edit<Box3D.Body>(row.entity, body) { body.engineOwnSpinLimit = physics.engineSpinLimit; }\n" +
            "    physics.engineSpinLimit = Math.Abs(limit);\n" +
            "}\n");

        // ---- Calls ----

        // A call of Physics', Ray's or a Collider's. Null for any other
        string PhysicsCall(InvocationExpressionSyntax call, IMethodSymbol method)
        {
            if (TouchCall(call, method) is string touch)
                return touch;
            if (LayerCall(call, method) is string layered)
                return layered;
            var owner = method.ContainingType;
            if (IsPurrPhysics(owner) && method.Name == "Rewind")
            {
                if (code == null)
                    return RefuseAt(call, "PCS0521", "`PurrPhysics.Rewind` can't be called here. Call it inside a method, not in a property, operator or constant.");
                var args = call.ArgumentList.Arguments;
                if (args.Count == 1)
                {
                    if (NoDevices(code) != null)
                        return RefuseAt(call, "PCS0533", "`PurrPhysics.Rewind(out ...)` needs the owner's view time. Call it in a [Simulate] or [On<T>] method, or pass a `ViewTime`.");
                    return code.PhysicsName + ".Rewind(" + code.ViewTimeName + ", out " + Expression(args[0].Expression) + ")";
                }
                if (args.Count == 2)
                    return code.PhysicsName + ".Rewind(" + Expression(args[0].Expression) + ", out " + Expression(args[1].Expression) + ")";
                return RefuseAt(call, "PCS0533", "`PurrPhysics.Rewind` takes `(out var world)` or `(viewTime, out var world)`.");
            }
            bool rewound = IsPurrPhysicsScene(owner);
            if (!IsUnityPhysics(owner) && !rewound && !IsRay(owner) && !(IsCollider(owner) && owner.Name == "Collider") && !IsRaycastHit(owner))
                return null;
            string key = owner.Name + "." + method.Name;
            if (!rewound && PhysicsRefused.TryGetValue(key, out var why))
                return RefuseAt(call, "PCS0533", $"`{key}` {why}");
            if (IsRay(owner) && method.Name == "GetPoint" && call.ArgumentList.Arguments.Count == 1 && ReceiverOf(call) is ExpressionSyntax along)
                return UnityRayPoint() + "(" + Expression(along) + ", " + Expression(call.ArgumentList.Arguments[0].Expression) + ")";
            if ((!IsUnityPhysics(owner) && !rewound) || !PhysicsQueries.Contains(method.Name))
                return RefuseAt(call, "PCS0533", $"`{key}` has no simulated version.");
            if (!rewound && code == null)
                return RefuseAt(call, "PCS0521", $"`{key}` can't be called here. Call it inside a method, not in a property, operator or constant.");
            var given = new Dictionary<string, ArgumentSyntax>(StringComparer.Ordinal);
            foreach (var argument in call.ArgumentList.Arguments)
                if (ParameterOf(argument, method) is IParameterSymbol p)
                    given[p.Name.ToLowerInvariant()] = argument;
            string arg(string name) => given.TryGetValue(name.ToLowerInvariant(), out var a) ? Expression(a.Expression) : null;

            // What every query takes last: how far, of which layers, and whether it meets triggers
            bool overlaps = method.Name.StartsWith("Overlap", StringComparison.Ordinal);
            string reach = arg("maxDistance") ?? QueryReach;
            string layers = Layers(call, method, given, overlaps ? AllLayers : DefaultRaycastLayers);
            string triggers = Triggers(given);
            if (layers == null || triggers == null)
                return "default";
            string hit = given.TryGetValue("hitinfo", out var hitInfo) ? "out " + Expression(hitInfo.Expression) : "out _";
            string ray = given.ContainsKey("ray") ? arg("ray") : given.ContainsKey("origin") ? UnityRayType() + " { origin = " + arg("origin") + ", direction = " + arg("direction") + " }" : null;
            string physics = rewound ? Expression(ReceiverOf(call)) : code.PhysicsName;
            string turned = arg("orientation") ?? "quaternion.identity";
            // A NonAlloc query is its All form's, held to the array it fills (Unity.Physics.Buffers)
            if (IsNonAllocQuery(method))
            {
                string stem = method.Name.Substring(0, method.Name.Length - "NonAlloc".Length);
                given.TryGetValue("results", out var results);
                string found = AskedQuery(overlaps ? stem : stem + "All", physics, ray, reach, layers, triggers, hit, turned, arg, rewound);
                return found == null ? RefuseAt(call, "PCS0533", $"`{key}` has no simulated version.") : HeldBuffer(call, method, results, found);
            }
            return AskedQuery(method.Name, physics, ray, reach, layers, triggers, hit, turned, arg, rewound)
                ?? RefuseAt(call, "PCS0533", $"`{key}` has no simulated version.");
        }

        // A query of Physics' (or a rewound PurrPhysicsScene's), by the name of the form that answers it (`RaycastAll`),
        // with what it's asked: the package's call. Null for a name that has none
        string AskedQuery(string name, string physics, string ray, string reach, string layers, string triggers, string hit, string turned, Func<string, string> arg, bool rewound = false)
        {
            switch (name)
            {
                case "Raycast":
                    return UnityQuery("UnityRaycast", rewound) + "(" + physics + ", " + ray + ", " + reach + ", " + layers + ", " + triggers + ", " + hit + ")";
                case "RaycastAll":
                    return UnityQuery("UnityRaycastAll", rewound) + "(" + physics + ", " + ray + ", " + reach + ", " + layers + ", " + triggers + ")";
                case "Linecast":
                    return UnityQuery("UnityLinecast", rewound) + "(" + physics + ", " + arg("start") + ", " + arg("end") + ", " + layers + ", " + triggers + ", " + hit + ")";
                case "SphereCast":
                    return UnityQuery("UnitySphereCast", rewound) + "(" + physics + ", " + ray + ", " + arg("radius") + ", " + reach + ", " + layers + ", " + triggers + ", " + hit + ")";
                case "SphereCastAll":
                    return UnityQuery("UnitySphereCastAll", rewound) + "(" + physics + ", " + ray + ", " + arg("radius") + ", " + reach + ", " + layers + ", " + triggers + ")";
                case "BoxCast":
                    return UnityQuery("UnityBoxCast", rewound) + "(" + physics + ", " + arg("center") + ", " + arg("halfExtents") + ", " + arg("direction") + ", " + turned + ", " + reach + ", " + layers + ", " + triggers + ", " + hit + ")";
                case "BoxCastAll":
                    return UnityQuery("UnityBoxCastAll", rewound) + "(" + physics + ", " + arg("center") + ", " + arg("halfExtents") + ", " + arg("direction") + ", " + turned + ", " + reach + ", " + layers + ", " + triggers + ")";
                case "CapsuleCast":
                    return UnityQuery("UnityCapsuleCast", rewound) + "(" + physics + ", " + arg("point1") + ", " + arg("point2") + ", " + arg("radius") + ", " + arg("direction") + ", " + reach + ", " + layers + ", " + triggers + ", " + hit + ")";
                case "CapsuleCastAll":
                    return UnityQuery("UnityCapsuleCastAll", rewound) + "(" + physics + ", " + arg("point1") + ", " + arg("point2") + ", " + arg("radius") + ", " + arg("direction") + ", " + reach + ", " + layers + ", " + triggers + ")";
                case "OverlapSphere":
                case "CheckSphere":
                    return UnityQuery("Unity" + name, rewound) + "(" + physics + ", " + arg("position") + ", " + arg("radius") + ", " + layers + ", " + triggers + ")";
                case "OverlapBox":
                case "CheckBox":
                    return UnityQuery("Unity" + name, rewound) + "(" + physics + ", " + arg("center") + ", " + arg("halfExtents") + ", " + turned + ", " + layers + ", " + triggers + ")";
                case "OverlapCapsule":
                    return UnityQuery("UnityOverlapCapsule", rewound) + "(" + physics + ", " + arg("point0") + ", " + arg("point1") + ", " + arg("radius") + ", " + layers + ", " + triggers + ")";
                case "CheckCapsule":
                    return UnityQuery("UnityCheckCapsule", rewound) + "(" + physics + ", " + arg("start") + ", " + arg("end") + ", " + arg("radius") + ", " + layers + ", " + triggers + ")";
            }
            return null;
        }

        // The layers a query is asked of, as the mask the package's filter takes: Unity's default for the query where
        // the call says none. A LayerMask is its bits, an int (Unity.Physics.Layers)
        string Layers(InvocationExpressionSyntax call, IMethodSymbol method, Dictionary<string, ArgumentSyntax> given, string otherwise)
        {
            var said = given.TryGetValue("layermask", out var a) ? a : given.TryGetValue("mask", out var b) ? b : null;
            return said == null ? otherwise : Expression(said.Expression);
        }

        // Whether a query meets triggers: QueryTriggerInteraction said where it's called. UseGlobal is Unity's default
        // setting, on (the project's own setting is the bake's to warn of: unity_physics.inc)
        string Triggers(Dictionary<string, ArgumentSyntax> given)
        {
            if (!given.TryGetValue("querytriggerinteraction", out var said))
                return "true";
            var value = model.GetConstantValue(said.Expression);
            if (!value.HasValue)
            {
                RefuseAt(said, "PCS0533", TriggersSaid);
                return null;
            }
            return Convert.ToInt32(value.Value) == 1 ? "false" : "true";
        }

        // ---- Helpers, written once into the output ----

        string UnityRaycastHit() => UseHit("UnityRaycastHit", "RaycastHit",
            "// Unity's RaycastHit: the entity of the body met (`transform`), that of its collider (`collider`: a part's,\n" +
            "// or the body's own), where, the surface there, and how far the query went.\n" +
            "struct UnityRaycastHit\n" +
            "{\n" +
            "    Entity entity;\n" +
            "    Entity part;\n" +
            "    float3 point;\n" +
            "    float3 normal;\n" +
            "    float distance;\n" +
            "}\n");

        // A struct of what a query met: its entity is Unity's `transform`, and its part the `collider`
        string UseHit(string name, string unity, string code)
        {
            Said(name + ".entity", unity + ".transform");
            Said(name + ".part", unity + ".collider");
            return Use(name, code);
        }

        string UnityColliderObject() => Use("UnityColliderObject",
            "// The object a collider of Unity's is on (its `gameObject`, its `transform`, its components): its own entity,\n" +
            "// but for a second collider of a kind on an object, which the build makes an entity of its own under the\n" +
            "// object's, a part of the body that no GameObject shows: its object is the one above it.\n" +
            "Entity UnityColliderObject(World world, Entity collider)\n" +
            "{\n" +
            "    if (world.Has<Box3D.Part>(collider) && !world.Has<UnityEngine.Source>(collider)) return world.Parent(collider);\n" +
            "    return collider;\n" +
            "}\n");

        // The facts file's `"namesSource": true` where the text asks an entity for UnityEngine.Source (UnityColliderObject,
        // UnityColliderObject2D): the bake declares that component where an asset holds simulated objects, and then for
        // this code too where none does, as a project's first build before its prefabs are made (unity_assets.c,
        // `source_named`). With no such asset no entity is a part, and the test is false.
        string SourceFacts() => helpers.ContainsKey("UnityColliderObject") || helpers.ContainsKey("UnityColliderObject2D") ? ",\n  \"namesSource\": true" : "";

        // Where an entity a query or a touch met is. Static scenery the build gave no Transform (a collider alone, with
        // nothing under it: unity_physics.inc, physics_no_transform) is where its body is, as Unity's object is, turned
        // as the body is, with a scale of 1 (its own scale is baked into its shapes). Anything else is where its
        // Transform puts it. Lowerer.Identity.Places.cs, Answer3D.
        string UnityPlace3D() => Use("UnityPlace3D",
            "// Where an entity a query or a touch met is, as a matrix: its Transform's, or for static scenery the build\n" +
            "// gave none, its body's place and turn, with a scale of 1.\n" +
            "float4x4 UnityPlace3D(World world, Entity entity)\n" +
            "{\n" +
            "    if (world.Has<Transform>(entity)) return world.LocalToWorld(entity);\n" +
            "    var body = world.Get<Box3D.Body>(entity);\n" +
            "    return float4x4.TRS(body.position, body.rotation, float3(1, 1, 1));\n" +
            "}\n");

        string UnityRotation3D()
        {
            UnityTurn();
            return Use("UnityRotation3D",
                "// The rotation of an entity a query or a touch met: its Transform's in the world, or for static scenery the\n" +
                "// build gave none, its body's.\n" +
                "quaternion UnityRotation3D(World world, Entity entity)\n" +
                "{\n" +
                "    if (world.Has<Transform>(entity)) return UnityTurn(world.ParentTurn(entity), world.ParentFlips(entity), world.Get<Transform>(entity).localRotation);\n" +
                "    return world.Get<Box3D.Body>(entity).rotation;\n" +
                "}\n");
        }

        string UnityScale3D()
        {
            UnityTurn();
            UnityLossyScale();
            return Use("UnityScale3D",
                "// The lossyScale of an entity a query or a touch met: its Transform's, or 1 for static scenery the build gave\n" +
                "// none (its scale is in its shapes).\n" +
                "float3 UnityScale3D(World world, Entity entity)\n" +
                "{\n" +
                "    if (!world.Has<Transform>(entity)) return float3(1, 1, 1);\n" +
                "    var own = world.Get<Transform>(entity);\n" +
                "    return UnityLossyScale(world.ParentToWorld(entity), UnityTurn(world.ParentTurn(entity), world.ParentFlips(entity), own.localRotation), own.localRotation, own.localScale);\n" +
                "}\n");
        }

        string UnityRayType() => Use("UnityRay",
            "// Unity's Ray: where it starts, and its direction, one long.\n" +
            "struct UnityRay\n" +
            "{\n" +
            "    float3 origin;\n" +
            "    float3 direction;\n" +
            "}\n");

        string UnityRayPoint() => Use("UnityRayPoint",
            "// Unity's Ray.GetPoint: the point `distance` along the ray.\n" +
            "float3 UnityRayPoint(" + UnityRayType() + " ray, float distance)\n" +
            "{\n" +
            "    return ray.origin + ray.direction * distance;\n" +
            "}\n");

        // A query's function, with those it calls (rewound: over a detached Box3D.Query scene)
        string UnityQuery(string name, bool rewound = false)
        {
            UnityRaycastHit();
            UnityRayType();
            var entry = QueryHelpers[name];
            if (!rewound || !entry.Code.Contains("Box3D.Physics"))
            {
                foreach (var needed in entry.Needs)
                    UnityQuery(needed);
                return Use(name, entry.Code);
            }
            string rewoundName = "UnityRewind" + name.Substring("Unity".Length);
            string body = entry.Code.Replace("Box3D.Physics", "Box3D.Query").Replace(name + "(", rewoundName + "(");
            foreach (var needed in entry.Needs)
            {
                string dep = UnityQuery(needed, true);
                if (dep != needed)
                    body = body.Replace(needed + "(", dep + "(");
            }
            return Use(rewoundName, body);
        }

        // Unity's queries with the package's. A direction is made one long, and a query along none meets nothing, as
        // Unity's (PhysicsScene); an endless one reaches 10,000 meters. A single cast passes by what it starts in,
        // as Unity's does; an All cast meets it at no distance, its normal against the way and its point zero, as
        // Unity's. Triggers are the package's sensors, a query's layers its filter's mask.
        static readonly Dictionary<string, (string[] Needs, string Code)> QueryHelpers = new Dictionary<string, (string[], string)>(StringComparer.Ordinal)
        {
            ["UnityQueryAlong"] = (new string[0],
                "// The way a query of Unity's goes and how far, from its direction and its distance: false for one that\n" +
                "// goes nowhere, which meets nothing.\n" +
                "bool UnityQueryAlong(float3 direction, float distance, out float3 along, out float reach)\n" +
                "{\n" +
                "    along = float3(0, 0, 0);\n" +
                "    reach = 0;\n" +
                "    float length = Math.Length(direction);\n" +
                "    if (!(length > 1.401298E-45) || !(distance > 0)) return false;\n" +
                "    along = direction / length;\n" +
                "    reach = distance < " + QueryReach + " ? distance : " + QueryReach + ";\n" +
                "    return true;\n" +
                "}\n"),
            ["UnityQueryFilter"] = (new string[0],
                "// Unity's layers as the package's filter: a collider is met where its layer's bit is in the mask.\n" +
                "Box3D.QueryFilter UnityQueryFilter(int layers)\n" +
                "{\n" +
                "    return Box3D.QueryFilter { category = -1, mask = long(layers) };\n" +
                "}\n"),
            ["UnityQueryHit"] = (new string[0],
                "// What the package met as Unity's RaycastHit, `reach` the length of the whole way.\n" +
                "UnityRaycastHit UnityQueryHit(Box3D.RayHit met, float reach)\n" +
                "{\n" +
                "    return UnityRaycastHit { entity = met.entity, part = met.part, point = met.point, normal = met.normal, distance = met.fraction * reach };\n" +
                "}\n"),
            ["UnityQueryHits"] = (new[] { "UnityQueryHit" },
                "// What an All query met, nearest first: what a cast starts in is met at no distance, its normal against the\n" +
                "// way and its point zero, as Unity's.\n" +
                "List<UnityRaycastHit> UnityQueryHits(List<Box3D.RayHit> met, float3 along, float reach)\n" +
                "{\n" +
                "    mut List<UnityRaycastHit> hits = [];\n" +
                "    foreach (var each in met)\n" +
                "    {\n" +
                "        mut var hit = UnityQueryHit(each, reach);\n" +
                "        if (each.fraction == 0)\n" +
                "        {\n" +
                "            hit.point = float3(0, 0, 0);\n" +
                "            hit.normal = -along;\n" +
                "        }\n" +
                "        hits.Add(hit);\n" +
                "    }\n" +
                "    return hits;\n" +
                "}\n"),
            ["UnityCapsuleShape"] = (new string[0],
                "// Unity's capsule from the centers of its two ends, as the package's: one standing along its y, turned from\n" +
                "// it, about the middle.\n" +
                "void UnityCapsuleShape(float3 point1, float3 point2, float radius, out Box3D.Capsule shape, out quaternion turn, out float3 middle)\n" +
                "{\n" +
                "    float3 axis = point2 - point1;\n" +
                "    float span = Math.Length(axis);\n" +
                "    middle = (point1 + point2) * 0.5;\n" +
                "    turn = span > 0 ? quaternion.FromToRotation(float3(0, 1, 0), axis / span) : quaternion.identity;\n" +
                "    shape = Box3D.Capsule { radius = radius, height = span + 2 * radius };\n" +
                "}\n"),
            ["UnityRaycast"] = (new[] { "UnityQueryAlong", "UnityQueryFilter", "UnityQueryHit" },
                "// Unity's Physics.Raycast: the first collider a ray meets within `distance`, passing what it starts inside.\n" +
                "bool UnityRaycast(Box3D.Physics physics, UnityRay ray, float distance, int layers, bool triggers, out UnityRaycastHit hit)\n" +
                "{\n" +
                "    hit = default;\n" +
                "    if (!UnityQueryAlong(ray.direction, distance, out var along, out var reach)) return false;\n" +
                "    if (!physics.Raycast(ray.origin, ray.origin + along * reach, out var met, default, triggers, UnityQueryFilter(layers))) return false;\n" +
                "    hit = UnityQueryHit(met, reach);\n" +
                "    return true;\n" +
                "}\n"),
            ["UnityRaycastAll"] = (new[] { "UnityQueryAlong", "UnityQueryFilter", "UnityQueryHits" },
                "// Unity's Physics.RaycastAll: every collider a ray meets within `distance`, nearest first.\n" +
                "List<UnityRaycastHit> UnityRaycastAll(Box3D.Physics physics, UnityRay ray, float distance, int layers, bool triggers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong(ray.direction, distance, out var along, out var reach)) return [];\n" +
                "    physics.RaycastAll(ray.origin, ray.origin + along * reach, out var met, triggers, UnityQueryFilter(layers));\n" +
                "    return UnityQueryHits(met, along, reach);\n" +
                "}\n"),
            ["UnityLinecast"] = (new[] { "UnityRaycast" },
                "// Unity's Physics.Linecast: a ray from `start` that goes as far as `end`.\n" +
                "bool UnityLinecast(Box3D.Physics physics, float3 start, float3 end, int layers, bool triggers, out UnityRaycastHit hit)\n" +
                "{\n" +
                "    float3 way = end - start;\n" +
                "    return UnityRaycast(physics, UnityRay { origin = start, direction = way }, Math.Length(way), layers, triggers, out hit);\n" +
                "}\n"),
            ["UnitySphereCast"] = (new[] { "UnityQueryAlong", "UnityQueryFilter", "UnityQueryHit" },
                "// Unity's Physics.SphereCast: the first collider a sphere meets going `distance` along a ray, passing what it\n" +
                "// starts in.\n" +
                "bool UnitySphereCast(Box3D.Physics physics, UnityRay ray, float radius, float distance, int layers, bool triggers, out UnityRaycastHit hit)\n" +
                "{\n" +
                "    hit = default;\n" +
                "    if (!UnityQueryAlong(ray.direction, distance, out var along, out var reach)) return false;\n" +
                "    if (!physics.Cast(Box3D.Sphere { radius = radius }, ray.origin, quaternion.identity, ray.origin + along * reach, out var met, default, triggers, false,\n" +
                "                      UnityQueryFilter(layers))) return false;\n" +
                "    hit = UnityQueryHit(met, reach);\n" +
                "    return true;\n" +
                "}\n"),
            ["UnitySphereCastAll"] = (new[] { "UnityQueryAlong", "UnityQueryFilter", "UnityQueryHits" },
                "// Unity's Physics.SphereCastAll: every collider a sphere meets going `distance` along a ray, nearest first.\n" +
                "List<UnityRaycastHit> UnitySphereCastAll(Box3D.Physics physics, UnityRay ray, float radius, float distance, int layers, bool triggers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong(ray.direction, distance, out var along, out var reach)) return [];\n" +
                "    physics.CastAll(Box3D.Sphere { radius = radius }, ray.origin, quaternion.identity, ray.origin + along * reach, out var met, triggers, UnityQueryFilter(layers));\n" +
                "    return UnityQueryHits(met, along, reach);\n" +
                "}\n"),
            ["UnityBoxCast"] = (new[] { "UnityQueryAlong", "UnityQueryFilter", "UnityQueryHit" },
                "// Unity's Physics.BoxCast: the first collider a box meets going `distance` from `center`, passing what it\n" +
                "// starts in.\n" +
                "bool UnityBoxCast(Box3D.Physics physics, float3 center, float3 halfExtents, float3 direction, quaternion orientation, float distance, int layers,\n" +
                "                  bool triggers, out UnityRaycastHit hit)\n" +
                "{\n" +
                "    hit = default;\n" +
                "    if (!UnityQueryAlong(direction, distance, out var along, out var reach)) return false;\n" +
                "    if (!physics.Cast(Box3D.Box { size = halfExtents * 2 }, center, orientation, center + along * reach, out var met, default, triggers, false,\n" +
                "                      UnityQueryFilter(layers))) return false;\n" +
                "    hit = UnityQueryHit(met, reach);\n" +
                "    return true;\n" +
                "}\n"),
            ["UnityBoxCastAll"] = (new[] { "UnityQueryAlong", "UnityQueryFilter", "UnityQueryHits" },
                "// Unity's Physics.BoxCastAll: every collider a box meets going `distance` from `center`, nearest first.\n" +
                "List<UnityRaycastHit> UnityBoxCastAll(Box3D.Physics physics, float3 center, float3 halfExtents, float3 direction, quaternion orientation, float distance,\n" +
                "                                      int layers, bool triggers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong(direction, distance, out var along, out var reach)) return [];\n" +
                "    physics.CastAll(Box3D.Box { size = halfExtents * 2 }, center, orientation, center + along * reach, out var met, triggers, UnityQueryFilter(layers));\n" +
                "    return UnityQueryHits(met, along, reach);\n" +
                "}\n"),
            ["UnityCapsuleCast"] = (new[] { "UnityQueryAlong", "UnityQueryFilter", "UnityQueryHit", "UnityCapsuleShape" },
                "// Unity's Physics.CapsuleCast: the first collider a capsule meets going `distance`, passing what it starts in.\n" +
                "bool UnityCapsuleCast(Box3D.Physics physics, float3 point1, float3 point2, float radius, float3 direction, float distance, int layers, bool triggers,\n" +
                "                      out UnityRaycastHit hit)\n" +
                "{\n" +
                "    hit = default;\n" +
                "    if (!UnityQueryAlong(direction, distance, out var along, out var reach)) return false;\n" +
                "    UnityCapsuleShape(point1, point2, radius, out var shape, out var turn, out var middle);\n" +
                "    if (!physics.Cast(shape, middle, turn, middle + along * reach, out var met, default, triggers, false, UnityQueryFilter(layers))) return false;\n" +
                "    hit = UnityQueryHit(met, reach);\n" +
                "    return true;\n" +
                "}\n"),
            ["UnityCapsuleCastAll"] = (new[] { "UnityQueryAlong", "UnityQueryFilter", "UnityQueryHits", "UnityCapsuleShape" },
                "// Unity's Physics.CapsuleCastAll: every collider a capsule meets going `distance`, nearest first.\n" +
                "List<UnityRaycastHit> UnityCapsuleCastAll(Box3D.Physics physics, float3 point1, float3 point2, float radius, float3 direction, float distance,\n" +
                "                                          int layers, bool triggers)\n" +
                "{\n" +
                "    if (!UnityQueryAlong(direction, distance, out var along, out var reach)) return [];\n" +
                "    UnityCapsuleShape(point1, point2, radius, out var shape, out var turn, out var middle);\n" +
                "    physics.CastAll(shape, middle, turn, middle + along * reach, out var met, triggers, UnityQueryFilter(layers));\n" +
                "    return UnityQueryHits(met, along, reach);\n" +
                "}\n"),
            ["UnityOverlapSphere"] = (new[] { "UnityQueryFilter" },
                "// Unity's Physics.OverlapSphere: the entities of the colliders in the sphere or touching it (a child collider's own), each\n" +
                "// once, in the order the package keeps them.\n" +
                "List<Entity> UnityOverlapSphere(Box3D.Physics physics, float3 position, float radius, int layers, bool triggers)\n" +
                "{\n" +
                "    physics.OverlapParts(Box3D.Sphere { radius = radius }, position, quaternion.identity, out var found, triggers, UnityQueryFilter(layers));\n" +
                "    return found;\n" +
                "}\n"),
            ["UnityOverlapBox"] = (new[] { "UnityQueryFilter" },
                "// Unity's Physics.OverlapBox: the entities of the colliders in the box or touching it.\n" +
                "List<Entity> UnityOverlapBox(Box3D.Physics physics, float3 center, float3 halfExtents, quaternion orientation, int layers, bool triggers)\n" +
                "{\n" +
                "    physics.OverlapParts(Box3D.Box { size = halfExtents * 2 }, center, orientation, out var found, triggers, UnityQueryFilter(layers));\n" +
                "    return found;\n" +
                "}\n"),
            ["UnityOverlapCapsule"] = (new[] { "UnityQueryFilter", "UnityCapsuleShape" },
                "// Unity's Physics.OverlapCapsule: the entities of the colliders in the capsule or touching it.\n" +
                "List<Entity> UnityOverlapCapsule(Box3D.Physics physics, float3 point0, float3 point1, float radius, int layers, bool triggers)\n" +
                "{\n" +
                "    UnityCapsuleShape(point0, point1, radius, out var shape, out var turn, out var middle);\n" +
                "    physics.OverlapParts(shape, middle, turn, out var found, triggers, UnityQueryFilter(layers));\n" +
                "    return found;\n" +
                "}\n"),
            ["UnityCheckSphere"] = (new[] { "UnityQueryFilter" },
                "// Unity's Physics.CheckSphere: whether a collider is in the sphere or touches it.\n" +
                "bool UnityCheckSphere(Box3D.Physics physics, float3 position, float radius, int layers, bool triggers)\n" +
                "{\n" +
                "    return physics.Overlap(Box3D.Sphere { radius = radius }, position, quaternion.identity, out _, triggers, UnityQueryFilter(layers));\n" +
                "}\n"),
            ["UnityCheckBox"] = (new[] { "UnityQueryFilter" },
                "// Unity's Physics.CheckBox: whether a collider is in the box or touches it.\n" +
                "bool UnityCheckBox(Box3D.Physics physics, float3 center, float3 halfExtents, quaternion orientation, int layers, bool triggers)\n" +
                "{\n" +
                "    return physics.Overlap(Box3D.Box { size = halfExtents * 2 }, center, orientation, out _, triggers, UnityQueryFilter(layers));\n" +
                "}\n"),
            ["UnityCheckCapsule"] = (new[] { "UnityQueryFilter", "UnityCapsuleShape" },
                "// Unity's Physics.CheckCapsule: whether a collider is in the capsule or touches it.\n" +
                "bool UnityCheckCapsule(Box3D.Physics physics, float3 start, float3 end, float radius, int layers, bool triggers)\n" +
                "{\n" +
                "    UnityCapsuleShape(start, end, radius, out var shape, out var turn, out var middle);\n" +
                "    return physics.Overlap(shape, middle, turn, out _, triggers, UnityQueryFilter(layers));\n" +
                "}\n"),
        };

        // Every public member of the types the queries bring (Physics, RaycastHit, Ray, Collider) is mapped or refused
        // with its reason (the coverage test, PhysicsCoverage.cs): what a table here names that the types don't have
        // is listed
        public static IReadOnlyList<string> QueryCoverage(Compilation compilation)
        {
            var problems = new List<string>();
            var named = new HashSet<string>(StringComparer.Ordinal);
            foreach (var typeName in new[] { "Physics", "RaycastHit", "Ray", "Collider" })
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
            foreach (var key in PhysicsRefused.Keys.Concat(PhysicsFields).Concat(PhysicsSettings.Keys.Select(k => "Physics." + k)).Concat(PhysicsQueries.Select(q => "Physics." + q))
                         .Where(k => !named.Contains(k)).OrderBy(k => k, StringComparer.Ordinal))
                problems.Add($"{key} is in the lowering's table, and Unity's has none");
            return problems;
        }
    }
}
