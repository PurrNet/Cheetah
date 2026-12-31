// The objects of 3D scenarios. Lengths are meters.
using UnityEngine;

namespace EngineAgainstMatch
{
    public abstract class Cases3D : Cases
    {
        protected override string Folder => "3d";

        // The match keeps a body up to 5 mm off or in what it touches, and PhysX another few: 3 cm is what nobody sees. A tick
        // sooner or later is the two solvers' order of moving and touching
        protected override Allowed[] Allowances => new[] { Place(0.03f), Turn(2), new Allowed { kind = "size", within = 0.001f }, Number(0.05f), Flag(1), Count(1), Word(1) };

        /// <summary>For what lands hard: a ball that comes at 8 m/s is some centimeters in the floor for a tick or two.</summary>
        protected static Allowed[] Soft => new[] { Place(0.12f, 2), Turn(4, 2) };

        protected static GameObject Box(string name, Vector3 at, Vector3 size, Vector3 turned = default, GameObject under = null)
        {
            var made = Thing(name, at, turned, under);
            made.AddComponent<BoxCollider>().size = size;
            return made;
        }

        protected static GameObject Ball(string name, Vector3 at, float radius = 0.5f, GameObject under = null)
        {
            var made = Thing(name, at, default, under);
            made.AddComponent<SphereCollider>().radius = radius;
            return made;
        }

        protected static GameObject Capsule(string name, Vector3 at, float radius = 0.4f, float height = 1.8f, Vector3 turned = default, GameObject under = null)
        {
            var made = Thing(name, at, turned, under);
            var its = made.AddComponent<CapsuleCollider>();
            its.radius = radius;
            its.height = height;
            return made;
        }

        /// <summary>A floor 40 m square whose top is at `top`.</summary>
        protected static GameObject Ground(float top = 0) => Box("Ground", V(0, top - 0.5f), V(40, 1, 40));

        /// <summary>A slope whose face goes through `foot` and rises toward +x by `degrees`.</summary>
        protected static GameObject Ramp(float degrees, Vector3 foot = default, string name = "Ramp")
        {
            var turn = Quaternion.Euler(0, 0, degrees);
            return Box(name, foot + turn * V(10, -0.5f), V(20, 1, 20), V(0, 0, degrees));
        }

        protected static GameObject Wall(float x, float turned = 0, string name = "Wall") => Box(name, V(x + 0.5f, 3), V(1, 6, 20), V(0, turned));

        /// <summary>An object with a mesh collider of its own mesh: `triangles` name three of `corners` each.</summary>
        protected static GameObject Shape(string name, Vector3 at, Vector3[] corners, int[] triangles, bool convex = false, Vector3 turned = default, GameObject under = null)
        {
            var mesh = Saved(new Mesh { name = name, vertices = corners, triangles = triangles }, name);
            var made = Thing(name, at, turned, under);
            var its = made.AddComponent<MeshCollider>();
            its.sharedMesh = mesh;
            its.convex = convex;
            return made;
        }

        /// <summary>A flat floor of two triangles, `half` meters to each side.</summary>
        protected static GameObject Quad(string name, float half, Vector3 at = default, Vector3 turned = default) =>
            Shape(name, at, new[] { V(-half, 0, -half), V(-half, 0, half), V(half, 0, half), V(half, 0, -half) }, new[] { 0, 1, 2, 0, 2, 3 }, false, turned);

        /// <summary>Gives an object a body of Unity's own.</summary>
        protected static GameObject Body(GameObject on, float mass = 1, bool falls = true, bool kinematic = false)
        {
            var its = on.AddComponent<Rigidbody>();
            its.mass = mass;
            its.useGravity = falls;
            its.isKinematic = kinematic;
            return on;
        }

        protected static PhysicsMaterial Made(string name, float friction, float bounce = 0, float? still = null,
            PhysicsMaterialCombine frictions = PhysicsMaterialCombine.Average, PhysicsMaterialCombine bounces = PhysicsMaterialCombine.Average)
        {
            return Saved(new PhysicsMaterial(name) { dynamicFriction = friction, staticFriction = still ?? friction, bounciness = bounce, frictionCombine = frictions, bounceCombine = bounces }, name, "physicMaterial");
        }

        protected static GameObject Of(GameObject on, PhysicsMaterial material)
        {
            foreach (var its in on.GetComponentsInChildren<Collider>()) its.sharedMaterial = material;
            return on;
        }

        protected static GameObject Trigger(GameObject on)
        {
            foreach (var its in on.GetComponents<Collider>()) its.isTrigger = true;
            return on;
        }

        protected static GameObject Layer(GameObject on, int layer)
        {
            on.layer = layer;
            return on;
        }
    }
}
