// What the physics sends a simulated class, in Unity's words: a touch starts (Touched) and ends (Parted), two bodies
// meet fast (Hit), a joint breaks (JointBroke), and 2D's under Unity's suffix (Touched2D, Parted2D, Hit2D). Each is a
// physics package's event (Box3D's Touched, Parted, Hit and JointBroke, Box2D's Touched, Parted and Hit), which the
// simulation hears for it and whose members it reads in the package's words (compiler/csharp/Lowering/Lowerer.Touches.cs);
// the package's own C# of those events isn't written (compiler/src/csharp_data.c). What was touched is a GameObject and
// its collider a Collider, as code names any other object: in simulated code each is an entity. Compiled where the
// project has Unity's physics module, and 2D's where it has the 2D one.

#if PURR_UNITY_PHYSICS || PURR_UNITY_PHYSICS2D
using UnityEngine;
#endif

namespace PurrNet.Cheetah
{
    public static partial class Events
    {
#if PURR_UNITY_PHYSICS
        /// <summary>
        /// Two colliders started touching, or one entered a trigger. It combines <c>OnCollisionEnter</c> and
        /// <c>OnTriggerEnter</c>, and is sent to both objects once per pair of colliders.
        /// </summary>
        public struct Touched : IEvent
        {
            /// <summary>The other object.</summary>
            public GameObject other;

            /// <summary>The other object's collider.</summary>
            public Collider collider;

            /// <summary>This object's collider.</summary>
            public Collider thisCollider;

            /// <summary>Whether one of the two colliders is a trigger.</summary>
            public bool trigger;

            /// <summary>The other object's velocity minus this one's, at the start of the tick.</summary>
            public Vector3 relativeVelocity;

            /// <summary>The points where the two colliders touch.</summary>
            public ContactPoint[] contacts;
        }

        /// <summary>
        /// Two colliders stopped touching, or one left a trigger. It combines <c>OnCollisionExit</c> and
        /// <c>OnTriggerExit</c>.
        /// </summary>
        public struct Parted : IEvent
        {
            /// <summary>The other object, or none if it was destroyed.</summary>
            public GameObject other;

            /// <summary>The other object's collider.</summary>
            public Collider collider;

            /// <summary>This object's collider.</summary>
            public Collider thisCollider;

            /// <summary>Whether one of the two colliders is a trigger.</summary>
            public bool trigger;
        }

        /// <summary>
        /// Two bodies hit each other faster than the physics hit speed. Sent to both objects every tick they keep
        /// hitting that fast.
        /// </summary>
        public struct Hit : IEvent
        {
            /// <summary>The other object.</summary>
            public GameObject other;

            /// <summary>Where they hit, in world space.</summary>
            public Vector3 point;

            /// <summary>The direction this object was pushed.</summary>
            public Vector3 normal;

            /// <summary>How fast they approached each other, in meters per second.</summary>
            public float speed;
        }

        /// <summary>
        /// A joint on this object broke, like Unity's <c>OnJointBreak</c>. The joint is still there this tick.
        /// </summary>
        public struct JointBroke : IEvent
        {
            /// <summary>The joint that broke.</summary>
            public Joint joint;

            /// <summary>The other object on the joint.</summary>
            public GameObject other;

            /// <summary>The force on the joint when it broke, in world space, in newtons.</summary>
            public Vector3 force;

            /// <summary>The torque on the joint when it broke, in newton meters.</summary>
            public Vector3 torque;
        }
#endif

#if PURR_UNITY_PHYSICS2D
        /// <summary>
        /// Two 2D colliders started touching, or one entered a trigger. It combines <c>OnCollisionEnter2D</c> and
        /// <c>OnTriggerEnter2D</c>, and is sent to both objects once per pair of colliders.
        /// </summary>
        public struct Touched2D : IEvent
        {
            /// <summary>The other object.</summary>
            public GameObject other;

            /// <summary>The other object's collider.</summary>
            public Collider2D collider;

            /// <summary>This object's collider. Unity's Collision2D calls it <c>otherCollider</c>.</summary>
            public Collider2D thisCollider;

            /// <summary>Whether one of the two colliders is a trigger.</summary>
            public bool trigger;

            /// <summary>The other object's velocity minus this one's, at the start of the tick.</summary>
            public Vector2 relativeVelocity;

            /// <summary>The points where the two colliders touch.</summary>
            public ContactPoint2D[] contacts;
        }

        /// <summary>
        /// Two 2D colliders stopped touching, or one left a trigger. It combines <c>OnCollisionExit2D</c> and
        /// <c>OnTriggerExit2D</c>.
        /// </summary>
        public struct Parted2D : IEvent
        {
            /// <summary>The other object, or none if it was destroyed.</summary>
            public GameObject other;

            /// <summary>The other object's collider.</summary>
            public Collider2D collider;

            /// <summary>This object's collider. Unity's Collision2D calls it <c>otherCollider</c>.</summary>
            public Collider2D thisCollider;

            /// <summary>Whether one of the two colliders is a trigger.</summary>
            public bool trigger;
        }

        /// <summary>Two 2D bodies hit each other faster than the physics hit speed. Sent to both objects.</summary>
        public struct Hit2D : IEvent
        {
            /// <summary>The other object.</summary>
            public GameObject other;

            /// <summary>The other object's collider.</summary>
            public Collider2D collider;

            /// <summary>This object's collider. Unity's Collision2D calls it <c>otherCollider</c>.</summary>
            public Collider2D thisCollider;

            /// <summary>Where they hit, in world space.</summary>
            public Vector2 point;

            /// <summary>The direction from this body to the other.</summary>
            public Vector2 normal;

            /// <summary>How fast they approached each other, in meters per second.</summary>
            public float speed;
        }
#endif
    }
}
