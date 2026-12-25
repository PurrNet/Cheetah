// A plain script that writes down each collision and trigger message Unity's own physics sends its object, with what
// it is handed, in the order Unity calls them (ChildCollidersMeasured): which objects' scripts Unity's PhysX tells of a
// touch, a child collider's among them.

using System.Collections.Generic;
using UnityEngine;

namespace Yard.Tests
{
    public class Heard : MonoBehaviour
    {
        public static readonly List<string> lines = new List<string>();
        public static readonly Dictionary<string, int> stays = new Dictionary<string, int>();
        public static int step;
        static int order;

        public static void Clear()
        {
            lines.Clear();
            stays.Clear();
            step = 0;
            order = 0;
        }

        static string Of(Collider c) => c == null ? "null" : c.gameObject.name + "'s " + c.GetType().Name + (c.isTrigger ? " (trigger)" : "");

        static string Of(Component c) => c == null ? "null" : c.gameObject.name;

        bool Ground(GameObject other) => other != null && other.name == "Ground";

        void Collided(string message, Collision c)
        {
            if (Ground(c.collider.gameObject)) return;
            var contact = c.contactCount > 0 ? $"{Of(c.GetContact(0).thisCollider)} / {Of(c.GetContact(0).otherCollider)}" : "none";
            var line = $"{name}.{message}: gameObject {Of(c.gameObject.transform)}, transform {Of(c.transform)}, collider {Of(c.collider)}, rigidbody {Of(c.rigidbody)}, contacts {c.contactCount}, contact 0 this / other {contact}";
            Write(message, line, Of(c.collider));
        }

        void Triggered(string message, Collider other)
        {
            if (Ground(other.gameObject)) return;
            var line = $"{name}.{message}: other {Of(other)}, its attachedRigidbody {Of(other.attachedRigidbody)}";
            Write(message, line, Of(other));
        }

        void Write(string message, string line, string other)
        {
            if (message.Contains("Stay"))
            {
                var key = $"{name}.{message} of {other}";
                stays.TryGetValue(key, out var count);
                stays[key] = count + 1;
                if (count > 0) return;
            }
            lines.Add($"step {step} #{order++} {line}");
        }

        void OnCollisionEnter(Collision c) => Collided(nameof(OnCollisionEnter), c);
        void OnCollisionStay(Collision c) => Collided(nameof(OnCollisionStay), c);
        void OnCollisionExit(Collision c) => Collided(nameof(OnCollisionExit), c);
        void OnTriggerEnter(Collider other) => Triggered(nameof(OnTriggerEnter), other);
        void OnTriggerStay(Collider other) => Triggered(nameof(OnTriggerStay), other);
        void OnTriggerExit(Collider other) => Triggered(nameof(OnTriggerExit), other);
    }
}
