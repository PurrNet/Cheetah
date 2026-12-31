// What does nothing: the members of the engines, of .NET and of Cheetah itself that only give a value, so that it's the
// same whether they're called or not. It's one list, by each member's full name, and all that isn't in it is taken to do
// something: a call of it that comes to no line is said (PUR0001), and it keeps its place among other calls. The game's own
// methods are never in it: their code is read (DoesNothing).
//
// A member goes in when it changes nothing at all, its own next answer included: Godot's GetNextPathPosition moves the
// agent on along its path, so it isn't here. `*` is each method of the type that gives a value; one that gives none, or
// that fills what it's given, is never meant by it. (purr-cs --effects-coverage: each name is a member there is, and one
// that nobody listed does something.)

using System;
using System.Collections.Generic;
using System.Linq;
using System.Runtime.CompilerServices;
using Microsoft.CodeAnalysis;

namespace PurrNet.Cheetah.CSharp
{
    public sealed partial class Lowerer
    {
        // Those that work a value out of what they're given and nothing else, or read one component
        const string QuietMembers = @"
            System.Math: *
            System.MathF: *
            System.Char: *
            Unity.Mathematics.math: *
            Unity.Mathematics.bool2: *
            Unity.Mathematics.bool3: *
            Unity.Mathematics.bool4: *
            Unity.Mathematics.int2: *
            Unity.Mathematics.int3: *
            Unity.Mathematics.int4: *
            Unity.Mathematics.float2: *
            Unity.Mathematics.float3: *
            Unity.Mathematics.float4: *
            Unity.Mathematics.double2: *
            Unity.Mathematics.double3: *
            Unity.Mathematics.double4: *
            Unity.Mathematics.float2x2: *
            Unity.Mathematics.float3x3: *
            Unity.Mathematics.float4x4: *
            Unity.Mathematics.double2x2: *
            Unity.Mathematics.double3x3: *
            Unity.Mathematics.double4x4: *
            Unity.Mathematics.quaternion: *
            UnityEngine.Mathf: *
            UnityEngine.Vector2: *
            UnityEngine.Vector3: *
            UnityEngine.Vector4: *
            UnityEngine.Vector2Int: *
            UnityEngine.Vector3Int: *
            UnityEngine.Quaternion: *
            UnityEngine.Matrix4x4: *
            UnityEngine.Color: *
            Godot.Mathf: *
            Godot.Vector2: *
            Godot.Vector3: *
            Godot.Vector4: *
            Godot.Vector2I: *
            Godot.Vector3I: *
            Godot.Quaternion: *
            Godot.Basis: *
            Godot.Transform2D: *
            Godot.Transform3D: *
            Godot.Color: *
            Godot.Rect2: *
            Godot.Rect2I: *
            Godot.Variant: *
            Godot.Node2D: ToLocal ToGlobal
            Godot.Node3D: ToLocal
            Godot.TileMapLayer: *
            Godot.TileData: *
            UnityEngine.BoundsInt: *
            UnityEngine.GridLayout: CellToLocal CellToLocalInterpolated LocalToCell CellToWorld WorldToCell LocalToWorld WorldToLocal GetLayoutCellCenter
            UnityEngine.Grid: GetCellCenterLocal GetCellCenterWorld
            UnityEngine.Tilemaps.Tilemap: GetCellCenterLocal GetCellCenterWorld GetTile HasTile GetTilesBlock ContainsTile GetUsedTilesCount GetColor GetTransformMatrix GetTileFlags GetColliderType
            PurrNet.Cheetah.Identities: GetComponent HasComponent Previous
            PurrNet.Cheetah.SimulatedIdentity: GetComponent HasComponent
            UnityEngine.Component: GetComponent()
            UnityEngine.GameObject: GetComponent()";

        // Those that look something up in the match, the scene, a text or a collection
        const string LookUpMembers = @"
            System.Object: GetType GetHashCode ReferenceEquals
            System.Enum: GetValues GetNames GetName IsDefined HasFlag
            System.BitConverter: *
            System.String: *
            System.Boolean: *
            System.Byte: *
            System.SByte: *
            System.Int16: *
            System.UInt16: *
            System.Int32: *
            System.UInt32: *
            System.Int64: *
            System.UInt64: *
            System.Single: *
            System.Double: *
            System.Decimal: *
            System.Nullable: GetValueOrDefault
            System.ValueTuple: CompareTo Equals GetHashCode
            System.HashCode: Combine
            System.Array: IndexOf LastIndexOf Exists Find FindAll FindIndex FindLast FindLastIndex TrueForAll BinarySearch GetLength GetValue ConvertAll
            System.Linq.Enumerable: *
            System.Collections.Generic.CollectionExtensions: GetValueOrDefault
            System.Collections.Generic.Comparer: Create Compare
            System.Collections.Generic.List: Contains IndexOf LastIndexOf Exists Find FindAll FindIndex FindLast FindLastIndex TrueForAll BinarySearch GetRange ConvertAll ToArray GetEnumerator
            System.Collections.Generic.Dictionary: ContainsKey ContainsValue GetEnumerator
            System.Collections.Generic.HashSet: Contains GetEnumerator IsSubsetOf IsSupersetOf IsProperSubsetOf IsProperSupersetOf Overlaps SetEquals
            System.Collections.Generic.Queue: Contains Peek ToArray GetEnumerator
            System.Collections.Generic.Stack: Contains Peek ToArray GetEnumerator
            UnityEngine.Component: GetComponent GetComponents GetComponentInChildren GetComponentsInChildren GetComponentInParent GetComponentsInParent TryGetComponent(out) CompareTag
            UnityEngine.GameObject: GetComponent GetComponents GetComponentInChildren GetComponentInParent GetComponentsInChildren GetComponentsInParent TryGetComponent(out) CompareTag Find FindWithTag FindGameObjectWithTag FindGameObjectsWithTag
            UnityEngine.Object: GetInstanceID FindObjectOfType FindObjectsOfType FindFirstObjectByType FindAnyObjectByType FindObjectsByType
            UnityEngine.Transform: GetSiblingIndex Find GetChild GetEnumerator
            UnityEngine.Resources: Load
            UnityEngine.Ray: GetPoint
            UnityEngine.RaycastHit2D: CompareTo
            UnityEngine.Camera: ScreenToWorldPoint ScreenPointToRay
            UnityEngine.Animator: GetBool GetFloat GetInteger
            UnityEngine.Input: GetKey GetKeyDown GetKeyUp GetMouseButton GetMouseButtonDown GetMouseButtonUp GetButton GetButtonDown GetButtonUp GetAxis GetAxisRaw GetTouch
            UnityEngine.InputSystem.IInputActionCollection2: FindAction
            UnityEngine.InputSystem.InputAction: ReadValue
            UnityEngine.InputSystem.InputAction.CallbackContext: ReadValue
            UnityEngine.InputSystem.InputActionAsset: FindAction FindActionMap
            UnityEngine.InputSystem.InputActionMap: FindAction
            UnityEngine.InputSystem.InputControl: ReadValue
            UnityEngine.InputSystem.InputValue: Get
            UnityEngine.AI.NavMesh: GetSettingsCount GetSettingsByIndex GetSettingsNameFromID
            UnityEngine.Physics: GetIgnoreCollision GetIgnoreLayerCollision
            UnityEngine.Physics2D: GetIgnoreCollision GetIgnoreLayerCollision GetLayerCollisionMask GetRayIntersection GetRayIntersectionAll
            UnityEngine.Collision: GetContact GetEnumerator
            UnityEngine.Collision2D: GetContact
            UnityEngine.Collider2D: GetShapeHash
            UnityEngine.PolygonCollider2D: GetPath GetTotalPointCount
            UnityEngine.Rigidbody: GetAccumulatedForce GetAccumulatedTorque GetPointVelocity GetRelativePointVelocity
            UnityEngine.Rigidbody2D: GetPoint GetPointVelocity GetRelativePoint GetRelativePointVelocity GetRelativeVector GetVector
            UnityEngine.SceneManagement.Scene: GetRootGameObjects
            UnityEngine.SceneManagement.SceneManager: GetActiveScene GetSceneAt GetSceneByName GetSceneByPath GetSceneByBuildIndex
            Godot.GodotObject: Get
            Godot.Node: GetOwner GetOwnerOrNull GetParent GetChildCount GetChild GetNode GetNodeOrNull GetTree GetViewport GetProcessDeltaTime GetPhysicsProcessDeltaTime GetMultiplayerAuthority
            Godot.Node3D: GetWorld3D
            Godot.CanvasItem: GetGlobalMousePosition GetViewportRect GetWorld2D
            Godot.Viewport: GetCamera3D GetCamera2D GetMousePosition GetVisibleRect
            Godot.Camera2D: GetScreenCenterPosition GetTargetPosition
            Godot.SceneTree: GetNodesInGroup CreateTimer
            Godot.GD: Load
            Godot.ResourceLoader: Load
            Godot.Input: GetVector GetAxis GetActionStrength GetActionRawStrength
            Godot.Time: GetTicksMsec GetTicksUsec
            Godot.MeshInstance3D: GetSurfaceOverrideMaterial
            Godot.CharacterBody2D: GetFloorNormal GetWallNormal GetPlatformVelocity GetSlideCollisionCount GetSlideCollision GetLastSlideCollision GetRealVelocity GetLastMotion
            Godot.CharacterBody3D: GetFloorNormal GetWallNormal GetPlatformVelocity GetSlideCollisionCount GetSlideCollision GetLastSlideCollision GetRealVelocity GetLastMotion
            Godot.PhysicsBody2D: GetGravity
            Godot.PhysicsBody3D: GetGravity
            Godot.CollisionObject2D: GetCollisionLayerValue GetCollisionMaskValue GetRid
            Godot.CollisionObject3D: GetCollisionLayerValue GetCollisionMaskValue GetRid
            Godot.KinematicCollision2D: GetTravel GetRemainder GetDepth GetPosition GetNormal GetAngle GetCollider GetColliderVelocity
            Godot.KinematicCollision3D: GetTravel GetRemainder GetDepth GetCollisionCount GetPosition GetNormal GetAngle GetCollider GetColliderVelocity
            Godot.PhysicsDirectSpaceState2D: IntersectRay IntersectShape CastMotion
            Godot.PhysicsDirectSpaceState3D: IntersectRay IntersectShape CastMotion
            Godot.PhysicsRayQueryParameters2D: Create
            Godot.PhysicsRayQueryParameters3D: Create
            Godot.RayCast2D: GetCollisionPoint GetCollisionNormal GetCollider GetColliderShape
            Godot.RayCast3D: GetCollisionPoint GetCollisionNormal GetCollider GetColliderShape
            Godot.NavigationObstacle3D: GetAvoidanceLayerValue GetNavigationMap GetRid
            Godot.NavigationRegion3D: GetNavigationLayerValue GetNavigationMap GetRid
            Godot.NavigationLink3D: GetGlobalStartPosition GetGlobalEndPosition GetNavigationLayerValue GetNavigationMap GetRid
            Godot.VehicleWheel3D: GetContactBody GetContactPoint GetContactNormal GetRpm GetSkidinfo
            Godot.XRController3D: GetFloat GetVector2
            PurrNet.Cheetah.Identities: TryGetComponent(out)
            PurrNet.Cheetah.SimulatedIdentity: TryGetComponent(out) FindAll
            PurrNet.Cheetah.Match: FindAll
            PurrNet.Cheetah.World: Get GetPrevious
            PurrNet.Cheetah.Found: Indexed Parallel GetEnumerator
            PurrNet.Cheetah.Query: Indexed GetEnumerator
            PurrNet.Cheetah.ParallelLoops: Indexed Parallel
            PurrNet.Cheetah.Navigation: For
            PurrNet.Cheetah.Grid2: GetEnumerator
            PurrNet.Cheetah.Geometry.Mesh: GetBounds
            PurrNet.Cheetah.HumanoidRig: GetStatus
            PurrNet.Cheetah.PurrAnimator: GetFloat GetBool GetInteger GetLayerName GetLayerIndex GetLayerWeight GetCurrentAnimatorStateInfo GetNextAnimatorStateInfo GetAnimatorTransitionInfo GetBoneTransform HasState
            PurrNet.Cheetah.PurrNavMeshAgent: GetAreaCost
            PurrNet.Cheetah.PurrNavigationAgent3D: GetNavigationLayerValue GetAvoidanceLayerValue GetAvoidanceMaskValue GetFinalPosition GetCurrentNavigationPath GetCurrentNavigationPathIndex
            PurrNet.Cheetah.PurrRigidbody: GetPointVelocity GetRelativePointVelocity GetAccumulatedForce GetAccumulatedTorque
            PurrNet.Cheetah.PurrRigidbody2D: GetPoint GetRelativePoint GetVector GetRelativeVector GetPointVelocity GetRelativePointVelocity
            PurrNet.Cheetah.PurrJoint2D: GetReactionForce GetReactionTorque
            PurrNet.Cheetah.PurrHingeJoint2D: GetMotorTorque
            PurrNet.Cheetah.PurrSliderJoint2D: GetMotorForce
            PurrNet.Cheetah.PurrWheelJoint2D: GetMotorTorque";

        static readonly Dictionary<string, HashSet<string>> quietMembers = MembersIn(QuietMembers), lookUpMembers = MembersIn(LookUpMembers);
        // What the lists have of each type asked about, whose full name takes a while to write
        static readonly ConditionalWeakTable<INamedTypeSymbol, HashSet<string>> quietOf = new ConditionalWeakTable<INamedTypeSymbol, HashSet<string>>(), lookUpOf = new ConditionalWeakTable<INamedTypeSymbol, HashSet<string>>();
        static readonly HashSet<string> none = new HashSet<string>();

        static Dictionary<string, HashSet<string>> MembersIn(string list) =>
            list.Split('\n').Select(line => line.Trim()).Where(line => line.Length > 0).Select(line => line.Split(':'))
                .ToDictionary(line => line[0], line => new HashSet<string>(line[1].Split(new[] { ' ' }, StringSplitOptions.RemoveEmptyEntries)));

        // Every member listed, as `Type.Member`, for the test that there is one
        public static IEnumerable<string> HarmlessMembers =>
            new[] { quietMembers, lookUpMembers }.SelectMany(list => list).SelectMany(type => type.Value.Select(member => type.Key + "." + member.Split('(')[0]));

        static readonly SymbolDisplayFormat FullName = new SymbolDisplayFormat(typeQualificationStyle: SymbolDisplayTypeQualificationStyle.NameAndContainingTypesAndNamespaces);

        // (each of Godot's nodes has a simulated class of its own, with the same members)
        public static string NamedInList(INamedTypeSymbol type) =>
            IsIdentityBase(type) ? "PurrNet.Cheetah.SimulatedIdentity" : (type.IsTupleType ? type.TupleUnderlyingType ?? type : type).ToDisplayString(FullName);

        static bool IsListed(bool quiet, IMethodSymbol method)
        {
            method = (method.ReducedFrom ?? method).OriginalDefinition;
            var type = method.ContainingType;
            var members = type == null ? none : (quiet ? quietOf : lookUpOf).GetValue(type, of => (quiet ? quietMembers : lookUpMembers).TryGetValue(NamedInList(of), out var its) ? its : none);
            // (`text.TryCopyTo(span)` gives a value, and writes)
            if (members.Count == 0 || method.ReturnsVoid || method.Parameters.Any(p => p.Type is IPointerTypeSymbol || p.Type is INamedTypeSymbol { Name: "Span" or "Memory" }))
                return false;
            // (one that fills what it's given does something, but for those that give what they found so)
            if (method.Parameters.Any(p => p.RefKind == RefKind.Out))
                return members.Contains(method.Name + "(out)");
            if (method.Parameters.Skip(method.IsExtensionMethod ? 1 : 0).Any(p => p.RefKind == RefKind.Ref || (p.Type is IArrayTypeSymbol || IsCollection(p.Type, "List")) && !NamespaceEquals(type.ContainingNamespace, "Godot") && !NamespaceEquals(type.ContainingNamespace, "System") && !NamespaceEquals(type.ContainingNamespace, "System.Linq")))
                return false;
            return members.Contains(method.Name) || method.Parameters.Length == 0 && members.Contains(method.Name + "()") || members.Contains("*");
        }

        // A method that isn't the game's own, and only gives a value
        public static bool IsHarmless(IMethodSymbol method) =>
            method.DeclaringSyntaxReferences.Length == 0 && (IsListed(true, method) || IsListed(false, method));

        // ...of which it takes nothing but what it's given, or a component: it may as well be asked twice
        static bool IsQuiet(IMethodSymbol method) =>
            method.DeclaringSyntaxReferences.Length == 0 && !IsGenerated(method) && IsListed(true, method);
    }
}
