// The objects of 2D scenarios. Lengths are meters.
using System.Collections.Generic;
using UnityEngine;

namespace EngineAgainstMatch
{
    public abstract class Cases2D : Cases
    {
        protected override string Folder => "2d";

        // Both engines' 2D physics are Box2D, two versions of it, and each keeps a gap or an overlap of up to a centimeter or two
        protected override Allowed[] Allowances => new[] { Place(0.03f), Turn(2), new Allowed { kind = "size", within = 0.001f }, Number(0.05f), Flag(1), Count(1), Word(1) };

        /// <summary>For what lands hard.</summary>
        protected static Allowed[] Soft => new[] { Place(0.1f, 2), Turn(4, 2) };

        /// <summary>The Friction Combine of an icy material is Unity's own, so ice is on both.</summary>
        protected static PhysicsMaterial2D Ice => Made("Ice", 0);

        protected static GameObject Box(string name, Vector3 at, Vector2 size, float turned = 0, GameObject under = null)
        {
            var made = Thing(name, at, V(0, 0, turned), under);
            made.AddComponent<BoxCollider2D>().size = size;
            return made;
        }

        protected static GameObject Ball(string name, Vector3 at, float radius = 0.5f, GameObject under = null)
        {
            var made = Thing(name, at, default, under);
            made.AddComponent<CircleCollider2D>().radius = radius;
            return made;
        }

        protected static GameObject Capsule(string name, Vector3 at, Vector2 size, float turned = 0, GameObject under = null)
        {
            var made = Thing(name, at, V(0, 0, turned), under);
            made.AddComponent<CapsuleCollider2D>().size = size;
            return made;
        }

        /// <summary>One collider of as many paths as are given: each goes round once.</summary>
        protected static GameObject Polygon(string name, Vector3 at, params Vector2[][] paths)
        {
            var made = Thing(name, at);
            var its = made.AddComponent<PolygonCollider2D>();
            its.pathCount = paths.Length;
            for (var i = 0; i < paths.Length; i++) its.SetPath(i, paths[i]);
            return made;
        }

        protected static GameObject Edge(string name, Vector3 at, params Vector2[] points)
        {
            var made = Thing(name, at);
            made.AddComponent<EdgeCollider2D>().SetPoints(new List<Vector2>(points));
            return made;
        }

        protected static Vector2 P(float x, float y) => new Vector2(x, y);

        /// <summary>A floor 40 m wide whose top is at `top`.</summary>
        protected static GameObject Ground(float top = 0) => Box("Ground", V(0, top - 0.5f), P(40, 1));

        /// <summary>A slope whose face goes through `foot` and rises toward +x by `degrees`.</summary>
        protected static GameObject Ramp(float degrees, Vector3 foot = default)
        {
            var turn = Quaternion.Euler(0, 0, degrees);
            return Box("Ramp", foot + turn * V(10, -0.5f), P(20, 1), degrees);
        }

        protected static GameObject Wall(float x, string name = "Wall") => Box(name, V(x + 0.5f, 3), P(1, 6));

        protected static GameObject Body(GameObject on, float mass = 1, float falls = 1, RigidbodyType2D type = RigidbodyType2D.Dynamic)
        {
            var its = on.AddComponent<Rigidbody2D>();
            its.bodyType = type;
            its.mass = mass;
            its.gravityScale = falls;
            return on;
        }

        protected static GameObject Kinematic(GameObject on) => Body(on, 1, 0, RigidbodyType2D.Kinematic);

        protected static PhysicsMaterial2D Made(string name, float friction, float bounce = 0) => Saved(new PhysicsMaterial2D(name) { friction = friction, bounciness = bounce }, name, "physicsMaterial2D");

        protected static GameObject Of(GameObject on, PhysicsMaterial2D material)
        {
            foreach (var its in on.GetComponentsInChildren<Collider2D>()) its.sharedMaterial = material;
            return on;
        }

        protected static GameObject Trigger(GameObject on)
        {
            foreach (var its in on.GetComponents<Collider2D>()) its.isTrigger = true;
            return on;
        }

        protected static GameObject Layer(GameObject on, int layer)
        {
            on.layer = layer;
            return on;
        }

        /// <summary>A U on its side, open toward -x, in a 2 m square: it isn't convex, and is cut into pieces.</summary>
        protected static readonly Vector2[] Hollow = { new Vector2(-1, -1), new Vector2(1, -1), new Vector2(1, 1), new Vector2(-1, 1), new Vector2(-1, 0.5f), new Vector2(0.5f, 0.5f), new Vector2(0.5f, -0.5f), new Vector2(-1, -0.5f) };

        /// <summary>A star of five points, a meter from its middle to each.</summary>
        protected static Vector2[] Star
        {
            get
            {
                var points = new Vector2[10];
                for (var i = 0; i < 10; i++)
                {
                    var angle = (90 + i * 36) * Mathf.Deg2Rad;
                    points[i] = new Vector2(Mathf.Cos(angle), Mathf.Sin(angle)) * (i % 2 == 0 ? 1 : 0.4f);
                }
                return points;
            }
        }
    }
}
