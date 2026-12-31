using System;
using System.Collections.Generic;
using System.Reflection;
using UnityEngine;

namespace PurrNet.Cheetah.Unity
{
    // The match's body of an entity, as plain C# reads it through the object's PurrRigidbody (PurrRunner.BodyOf)
    internal struct PurrBody
    {
        internal Vector3 Velocity, AngularVelocity, Position, CenterOfMass;
        internal Quaternion Rotation;
        internal bool Kinematic, Gravity, Asleep, AutomaticCenterOfMass, Rewind;
        internal float LinearDamping, AngularDamping, Mass, MaxAngularVelocity; // (negative: the project's)
    }

    // ...and one of its joints, as plain C# reads it through the joint's component (PurrRunner.Joint3DOf): the Box3D
    // package's Joint and the two bodies it holds, `B` the object's own and `A` the connected one's (or the joint's own
    // static body, of one to the world), as purr unity bakes a joint; and its Measured where it has one
    internal struct PurrJoint3DRead
    {
        internal PurrBody A, B;
        internal Vector3 AnchorA, AnchorB, Force, Torque, MeasuredForce, MeasuredTorque;
        internal Quaternion RotationA, RotationB;
        internal bool Enabled, Measured;
    }

    // What Unity's own physics sees of the match's objects (PurrRunner.physicsMirror)
    public enum PhysicsMirror
    {
        // Nothing the match moves: the colliders of an object with a PurrRigidbody, a PurrRigidbody2D or a
        // CharacterController (on it or above it) are turned off, and cost Unity's physics nothing. A collider with
        // no body is scenery, the match's and Unity's both, and is left as it is: Unity's own bodies land on it
        Off,
        // Every collider on, and Unity's physics told where the moved ones are as a query or a step of its own asks
        // (Physics.autoSyncTransforms, while the game runs): a frame no plain script queries pays nothing for them
        WhenAsked,
        // Every collider on, and Unity's physics told where the moved ones are once each frame that moved one
        // (Physics.SyncTransforms()): the Physics Debugger right every frame, for a cost in each frame that moved one
        EveryFrame,
    }

    // The simulation's physics as Unity sees it. The match's bodies are the package's
    // own components (PurrRigidbody, PurrRigidbody2D, which purr unity bakes into the Box3D and Box2D packages'), so
    // no object of the match has a body of Unity's, and Unity's physics is the project's: the runner never sets how
    // it steps, never steps it and touches no Rigidbody. What the two share is Unity's colliders, which are the
    // match's shapes and Unity's physics' own too, and the mirror says what Unity's physics sees of them. Off (the
    // default), the colliders of what the match moves are turned off as an object first shows its entity, and
    // scenery's are left, for Unity's own bodies (debris, a ragdoll) to land on. WhenAsked and EveryFrame leave every
    // collider on and keep Unity's physics told where the moved ones are, for a plain script's Physics.Raycast and
    // the Physics Debugger. An object with UnityOnlyPhysics, or with a Rigidbody of Unity's own, on it or above it, is
    // Unity's physics' and left as it is; but the Rigidbody2D a CompositeCollider2D requires (HoldsAComposite).
    public sealed unsafe partial class PurrRunner
    {
        [Tooltip("What Unity's own physics sees of the match's objects. Off: only colliders without a body (scenery). When Asked: all colliders, updated when you run a query or Unity's physics steps. Every Frame: all colliders, updated every frame, which costs the most.")]
        public PhysicsMirror physicsMirror = PhysicsMirror.Off;

        // Whether the object is Unity's physics' own: UnityOnlyPhysics, or a Rigidbody or Rigidbody2D of Unity's, on
        // it or above it, which purr unity left out of the match with all under it (physics_unity_only,
        // compiler/cli/unity_physics.inc: the same rule). Asked once as it first shows an entity, and nothing of its
        // colliders is touched. A project with neither of Unity's physics modules has no collider, and asks nothing
        static bool UnitysPhysics(PurrEntity view)
        {
#if PURR_UNITY_PHYSICS || PURR_UNITY_PHYSICS2D
            if (view.GetComponentInParent<UnityOnlyPhysics>(true) != null) return true;
#endif
#if PURR_UNITY_PHYSICS
            if (view.GetComponentInParent<Rigidbody>(true) != null) return true;
#endif
#if PURR_UNITY_PHYSICS2D
            var flat = view.GetComponentInParent<Rigidbody2D>(true);
            while (flat != null)
            {
                if (!HoldsAComposite(flat)) return true;
                var above = flat.transform.parent;
                flat = above != null ? above.GetComponentInParent<Rigidbody2D>(true) : null;
            }
#endif
            return false;
        }

        // ---------------------------------------------------------------------------------------------------------------
        // The match's body of an entity, for plain C#'s reads of its PurrRigidbody (through the identity host): the
        // Box3D package's Body as the frame's packet has it, its fields found by name in the running game's schema once
        // a schema. Asking reads the Body from the match from then on (the packet is written again with it the first
        // time), so a game no plain C# reads a body of pays nothing for it.
        PurrSchema bodySchema;
        int bodyType = -1, bodyVelocity, bodyAngularVelocity, bodyPosition, bodyRotation, bodyKind, bodyKindSize, bodyGravity,
            bodyLinearDamping, bodyAngularDamping, bodyAsleep, bodyMass, bodyAutomaticCenter, bodyCenter, bodyRewind, bodySpinLimit;

        const int BodyKinematic = 1; // Box3D.BodyType's Kinematic: Static, Kinematic, Dynamic

        // The packet's entity `entity`'s Body: false where it has none (an object no PurrRigidbody or collider of which
        // was baked, as one UnityOnlyPhysics keeps Unity's), or the running game's Body isn't laid out as the package's
        internal bool BodyOf(int entity, out PurrBody body)
        {
            body = default;
            if (schema == null) return false;
            if (bodySchema != schema) BodyLaid();
            if (bodyType < 0 || !Ask(bodyType)) return false;
            var row = Row(bodyType, entity);
            if (row < 0) return false;
            var at = packet.Row((uint)bodyType, row, out _);
            if (at == null) return false;
            body.Velocity = BodyVector(at + bodyVelocity);
            body.AngularVelocity = BodyVector(at + bodyAngularVelocity);
            body.Position = BodyVector(at + bodyPosition);
            var q = (float*)(at + bodyRotation);
            body.Rotation = new Quaternion(q[0], q[1], q[2], q[3]);
            var kind = bodyKindSize == 1 ? at[bodyKind] : bodyKindSize == 2 ? *(ushort*)(at + bodyKind) : *(int*)(at + bodyKind);
            body.Kinematic = kind == BodyKinematic;
            body.Gravity = *(float*)(at + bodyGravity) != 0;
            body.LinearDamping = *(float*)(at + bodyLinearDamping);
            body.AngularDamping = *(float*)(at + bodyAngularDamping);
            body.Asleep = at[bodyAsleep] != 0;
            body.Mass = *(float*)(at + bodyMass);
            body.AutomaticCenterOfMass = at[bodyAutomaticCenter] != 0;
            body.CenterOfMass = BodyVector(at + bodyCenter);
            body.Rewind = at[bodyRewind] != 0;
            body.MaxAngularVelocity = bodySpinLimit < 0 ? -1 : *(float*)(at + bodySpinLimit);
            return true;
        }

        // Purr is left-handed, y up, z forward, as Unity: the same numbers
        static Vector3 BodyVector(byte* at)
        {
            var v = (float*)at;
            return new Vector3(v[0], v[1], v[2]);
        }

        // Where the running game's Body has each field read: none (bodyType -1) for a game without Box3D, or one whose
        // Body has another shape than the package's
        void BodyLaid()
        {
            bodySchema = schema;
            bodyType = joint3DType = measured3DType = -1;
            joint3DFound.Clear();
            var index = schema.TypeIndex("Box3D.Body");
            var t = schema.Type(index);
            if (t == null) return;
            // A field of the type `type` (any, where it's null: an Entity's) and `size`
            bool Laid(string name, string type, uint size, out int offset)
            {
                var f = t.Field(name);
                offset = f != null ? (int)f.offset : 0;
                return f != null && (type == null || f.type == type) && f.size == size && f.offset + size <= t.size;
            }
            var kind = t.Field("type");
            if (kind == null || kind.kind != "enum" || (kind.size != 1 && kind.size != 2 && kind.size != 4) || kind.offset + kind.size > t.size) return;
            bodyKind = (int)kind.offset;
            bodyKindSize = (int)kind.size;
            if (!Laid("velocity", "float3", 12, out bodyVelocity) || !Laid("angularVelocity", "float3", 12, out bodyAngularVelocity)
                || !Laid("position", "float3", 12, out bodyPosition) || !Laid("rotation", "quaternion", 16, out bodyRotation)
                || !Laid("gravityScale", "float", 4, out bodyGravity) || !Laid("linearDamping", "float", 4, out bodyLinearDamping)
                || !Laid("angularDamping", "float", 4, out bodyAngularDamping) || !Laid("asleep", "bool", 1, out bodyAsleep)
                || !Laid("mass", "float", 4, out bodyMass) || !Laid("automaticCenterOfMass", "bool", 1, out bodyAutomaticCenter)
                || !Laid("centerOfMass", "float3", 12, out bodyCenter) || !Laid("rewind", "bool", 1, out bodyRewind))
                return;
            if (!Laid("maxAngularVelocity", "float", 4, out bodySpinLimit)) bodySpinLimit = -1; // Only in a game whose code names one
            bodyType = index;
            index = schema.TypeIndex("Box3D.Joint");
            t = schema.Type(index);
            if (t == null) return;
            if (!Laid("a", null, 16, out joint3DA) || !Laid("b", null, 16, out joint3DB) || !Laid("anchorA", "float3", 12, out joint3DAnchorA)
                || !Laid("anchorB", "float3", 12, out joint3DAnchorB) || !Laid("rotationA", "quaternion", 16, out joint3DRotationA)
                || !Laid("rotationB", "quaternion", 16, out joint3DRotationB) || !Laid("enabled", "bool", 1, out joint3DEnabled)
                || !Laid("force", "float3", 12, out joint3DForce) || !Laid("torque", "float3", 12, out joint3DTorque))
                return;
            joint3DType = index;
            index = schema.TypeIndex("Box3D.Measured");
            t = schema.Type(index);
            if (t == null) return;
            if (!Laid("force", "float3", 12, out measured3DForce) || !Laid("torque", "float3", 12, out measured3DTorque)) return;
            measured3DType = index;
        }

        // ---------------------------------------------------------------------------------------------------------------
        // The match's 3D joints, for plain C#'s reads of a PurrHingeJoint's angle and velocity and a PurrJoint's
        // currentForce and currentTorque, as Joint2DOf has the 2D's: the Box3D package's Joint, its Measured, and its two
        // bodies as the frame's packet has them, laid out with the Body (BodyLaid). Asking reads the types from the match
        // from then on, so a game no plain C# reads a joint of pays nothing for them.
        int joint3DType = -1, joint3DA, joint3DB, joint3DAnchorA, joint3DAnchorB, joint3DRotationA, joint3DRotationB, joint3DEnabled,
            joint3DForce, joint3DTorque;
        int measured3DType = -1, measured3DForce, measured3DTorque;

        // Where each joint plain C# read was found in the packet, looked at again first next time (as joint2DFound)
        readonly Dictionary<(int entity, string settings, int nth), int> joint3DFound = new();

        // The `nth` (from 0) joint of the object the packet's entity `entity` is whose settings are `settings` (the
        // package's component of the kind: "Box3D.RevoluteJoint"), or of any kind where it's null: an entity under the
        // object's whose Joint's `b` is the object, as purr unity bakes a joint, in the packet's order. False where
        // there's none (one the bake didn't join, one broken or destroyed), or the running game hasn't the package's types
        internal bool Joint3DOf(int entity, string settings, int nth, out PurrJoint3DRead joint)
        {
            joint = default;
            if (schema == null || (uint)entity >= (uint)packet.EntityCount) return false;
            if (bodySchema != schema) BodyLaid();
            if (joint3DType < 0 || bodyType < 0) return false;
            var kind = settings != null ? schema.TypeIndex(settings) : -1;
            if ((settings != null && kind < 0) || !Ask(joint3DType) || !Ask(bodyType) || (kind >= 0 && !Ask(kind))) return false;
            if (measured3DType >= 0 && !Ask(measured3DType)) return false;
            var own = packet.Entity(entity);
            var key = (entity, settings, nth);
            var at = -1;
            byte* found = null;
            if (joint3DFound.TryGetValue(key, out var was) && (found = Joint3DAt(was, entity, own, kind)) != null) at = was;
            if (found == null)
            {
                var count = packet.EntityCount;
                for (var i = 0; i < count && found == null; i++)
                {
                    var j = Joint3DAt(i, entity, own, kind);
                    if (j == null || nth-- > 0) continue;
                    found = j;
                    at = i;
                    joint3DFound[key] = i;
                }
                if (found == null) return false;
            }
            var a = PlaceOf(((ulong*)(found + joint3DA))[0], ((ulong*)(found + joint3DA))[1]);
            if (!BodyOf(entity, out joint.B) || a < 0 || !BodyOf(a, out joint.A)) return false;
            joint.AnchorA = BodyVector(found + joint3DAnchorA);
            joint.AnchorB = BodyVector(found + joint3DAnchorB);
            var q = (float*)(found + joint3DRotationA);
            joint.RotationA = new Quaternion(q[0], q[1], q[2], q[3]);
            q = (float*)(found + joint3DRotationB);
            joint.RotationB = new Quaternion(q[0], q[1], q[2], q[3]);
            joint.Enabled = found[joint3DEnabled] != 0;
            joint.Force = BodyVector(found + joint3DForce);
            joint.Torque = BodyVector(found + joint3DTorque);
            var mr = measured3DType >= 0 ? Row(measured3DType, at) : -1;
            var m = mr >= 0 ? packet.Row((uint)measured3DType, mr, out _) : null;
            if (m != null)
            {
                joint.Measured = true;
                joint.MeasuredForce = BodyVector(m + measured3DForce);
                joint.MeasuredTorque = BodyVector(m + measured3DTorque);
            }
            return true;
        }

        // The packet's entity `i`'s Joint where it is a joint of the object `entity` (`own`) with the settings `kind`
        // (any where it's -1): under it, its `b` the object
        byte* Joint3DAt(int i, int entity, PurrEntityRow own, int kind)
        {
            if ((uint)i >= (uint)packet.EntityCount) return null;
            var row = packet.Entity(i);
            if (row.parent != (uint)entity || row.local) return null;
            var at = Row(joint3DType, i);
            if (at < 0 || (kind >= 0 && Row(kind, i) < 0)) return null;
            var j = packet.Row((uint)joint3DType, at, out _);
            if (j == null || ((ulong*)(j + joint3DB))[0] != own.birth || ((ulong*)(j + joint3DB))[1] != own.lineage) return null;
            return j;
        }

#if PURR_UNITY_PHYSICS
        // An object with a collider was placed this frame, as Leave hears before each write: one runner runs at a time
        static bool physicsPlaced;
        bool physicsSyncSet, physicsSyncBefore;

        // The package's body and character controller, found by name: they are the API's (Runtime/Api), which this assembly doesn't reference
        static readonly Type PurrBodyClass = Type.GetType("PurrNet.Cheetah.PurrRigidbody, PurrNet.Cheetah.Api");
        static readonly Type PurrControllerClass = Type.GetType("PurrNet.Cheetah.PurrCharacterController, PurrNet.Cheetah.Api");

        void PhysicsStart()
        {
            physicsPlaced = false;
#if UNITY_EDITOR
            touchSaid.Clear();
#endif
        }

        void PhysicsStop()
        {
            PhysicsSyncWhenAsked(false);
        }

        // Unity syncing moved colliders itself before a query or a step, as WhenAsked has it, and as the project had it
        // once the runner ends. Physics.autoSyncTransforms is deprecated from 6000.6 on (a warning, not an error: it
        // still does what it did), with Physics.SyncTransforms() named in its place, which is EveryFrame
        void PhysicsSyncWhenAsked(bool on)
        {
            if (on == physicsSyncSet) return;
#pragma warning disable CS0618
            if (on)
            {
                physicsSyncBefore = Physics.autoSyncTransforms;
                Physics.autoSyncTransforms = true;
            }
            else Physics.autoSyncTransforms = physicsSyncBefore;
#pragma warning restore CS0618
            physicsSyncSet = on;
        }

        static readonly List<Collider> boundColliders = new List<Collider>();

        // A GameObject shows an entity from now on: its colliders the mirror's, or, Off, turned off where the match
        // moves them (a body on the object or above it, whose part a collider under it is). `unitys`: UnitysPhysics
        void PhysicsBound(PurrEntity view, bool unitys)
        {
            view.Collides = false;
            if (unitys) return;
#if UNITY_EDITOR
            PhysicsUnheard(view);
#endif
            if (physicsMirror != PhysicsMirror.Off)
            {
                view.Collides = view.GetComponentInChildren<Collider>(true) != null;
                return;
            }
            if ((PurrBodyClass == null || view.GetComponentInParent(PurrBodyClass, true) == null)
                && (PurrControllerClass == null || view.GetComponentInParent(PurrControllerClass, true) == null)
                && view.GetComponentInParent<CharacterController>(true) == null)
                return; // Scenery: Unity's physics' too
            view.GetComponents(boundColliders);
            foreach (var collider in boundColliders) collider.enabled = false;
            boundColliders.Clear();
        }
        static void PhysicsMoved(PurrEntity view)
        {
            if (view.Collides) physicsPlaced = true;
        }

        // Once the frame's objects are placed: Unity's colliders where the simulation put them, as the mirror says.
        // The setting is read each frame (a test, or a project's own script, may change it after the runner starts)
        void PhysicsPlaced()
        {
            PhysicsSyncWhenAsked(physicsMirror == PhysicsMirror.WhenAsked && Application.isPlaying);
            if (physicsMirror != PhysicsMirror.Off) MirrorPlaced(mirror3D); // What code switched (PurrRunner.Colliders.cs)
            if (!physicsPlaced) return;
            physicsPlaced = false;
            if (physicsMirror == PhysicsMirror.EveryFrame) Physics.SyncTransforms();
        }

#if UNITY_EDITOR
        // A plain script's touch message on a simulated object, said in the editor's Console as the object first shows
        // its entity, once a class each game, with the script to click: the simulation's physics moves the object, so
        // Unity's never finds it touching anything and never sends the message (only an object Unity's own physics
        // moves, a Rigidbody of Unity's own, touching it would). A simulated class's own is the lowering's to say
        // (PCS0909), and what is marked is renamed (IdentityMessages), so neither is looked at here. Only the scene
        // says which object a script is on, which no compile knows: so it is said here, and costs the editor alone.
        static readonly string[] TouchMessages = { "OnCollisionEnter", "OnCollisionExit", "OnCollisionStay", "OnTriggerEnter", "OnTriggerExit", "OnTriggerStay" };
        static readonly Dictionary<Type, string> touchOf = new Dictionary<Type, string>(); // A script's class: its first touch message, or null
        static readonly HashSet<Type> touchSaid = new HashSet<Type>();
        static readonly List<MonoBehaviour> touchScripts = new List<MonoBehaviour>(), touchBeside = new List<MonoBehaviour>();
        static readonly List<Collider> touchColliders = new List<Collider>();

        // The entity's object a collider is in: not a plain one, which moves nothing (PurrRunner.Plain.cs)
        static PurrEntity Over(Collider collider)
        {
            var over = collider.GetComponentInParent<PurrEntity>(true);
            while (over != null && over.Plain) over = over.transform.parent != null ? over.transform.parent.GetComponentInParent<PurrEntity>(true) : null;
            return over;
        }

        static void PhysicsUnheard(PurrEntity view)
        {
            if (view.Plain) return;
            view.GetComponentsInChildren(true, touchColliders);
            var simulated = (PurrBodyClass != null && view.TryGetComponent(PurrBodyClass, out _))
                || (PurrControllerClass != null && view.TryGetComponent(PurrControllerClass, out _));
            foreach (var collider in touchColliders)
            {
                if (Over(collider) != view) continue; // Another entity's
                if (collider.gameObject == view.gameObject) simulated = true;
                else Unheard(view, collider.gameObject);
            }
            touchColliders.Clear();
            if (simulated) Unheard(view, view.gameObject);
        }

        static void Unheard(PurrEntity view, GameObject on)
        {
            on.GetComponents(touchScripts);
            foreach (var script in touchScripts)
            {
                if (script == null) continue; // A script the project no longer has
                var type = script.GetType();
                if (!touchOf.TryGetValue(type, out var message)) touchOf[type] = message = TouchMessage(type);
                if (message == null || !touchSaid.Add(type)) continue;
                var collision = message.StartsWith("OnCollision", StringComparison.Ordinal);
                var stay = message.EndsWith("Stay", StringComparison.Ordinal);
                var exit = message.EndsWith("Exit", StringComparison.Ordinal);
                var given = collision ? "Collision collision" : "Collider other";
                var mark = exit ? "On<Events.Parted>" : "On<Events.Touched>";
                // A Stay has no Local form (it would run at this machine's frame, many ticks' at once): it is the game's,
                // and what only shows it is a field a [View] method reads
                var write = stay
                    ? $"Write it as `[{mark}] void {message}({given})` in {SimulatedClassOn(view.gameObject)}"
                      : $"Write it as `[{mark}, Local] void {message}({given})` in {SimulatedClassOn(view.gameObject)}. Remove Local if it changes the match";
                Debug.LogWarning($"Purr: {type.Name}.{message} on {on.name} never runs, because simulated physics moves {view.name}. {write}.", script);
            }
            touchScripts.Clear();
        }

        // The first of Unity's touch messages a plain script's class has, its base classes' too; null for a simulated
        // class (the lowering says its own) and for one with none
        static string TouchMessage(Type type)
        {
            for (var t = type; t != null && t != typeof(MonoBehaviour); t = t.BaseType)
            {
                if (t.FullName == "PurrNet.Cheetah.SimulatedIdentity") return null;
            }
            for (var t = type; t != null && t != typeof(MonoBehaviour); t = t.BaseType)
            {
                foreach (var method in t.GetMethods(BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic | BindingFlags.DeclaredOnly))
                {
                    if (Array.IndexOf(TouchMessages, method.Name) >= 0) return method.Name;
                }
            }
            return null;
        }

        // A simulated class on the object, by name, for where to write a message the simulation sends
        static string SimulatedClassOn(GameObject on)
        {
            on.GetComponents(touchBeside);
            string found = null;
            foreach (var script in touchBeside)
            {
                for (var t = script != null ? script.GetType().BaseType : null; found == null && t != null; t = t.BaseType)
                {
                    if (t.FullName == "PurrNet.Cheetah.SimulatedIdentity") found = script.GetType().Name;
                }
            }
            touchBeside.Clear();
            return found != null ? $"{found}, the simulated class on {on.name}" : $"a simulated class (a SimulatedIdentity) on {on.name}";
        }
#endif
#else
        // A project without Unity's physics module has no collider
        void PhysicsStart() { }
        void PhysicsStop() { }
        void PhysicsBound(PurrEntity view, bool unitys) { }
        static void PhysicsMoved(PurrEntity view) { }
        void PhysicsPlaced() { }
#endif
    }
}
