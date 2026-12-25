// A plain script that writes down each 2D collision and trigger message Unity's own 2D physics sends its object, with
// what it is handed, in the order Unity calls them (ChildColliders2DMeasured): which objects' scripts Unity's 2D
// physics tells of a touch, a child collider's among them.

using System.Collections.Generic;
using UnityEngine;

namespace Yard2D.Tests
{
    public class Heard2D : MonoBehaviour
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

        static string Of(Collider2D c) => c == null ? "null" : c.gameObject.name + "'s " + c.GetType().Name + (c.isTrigger ? " (trigger)" : "");

        static string Of(Component c) => c == null ? "null" : c.gameObject.name;

        static bool Ground(GameObject other) => other != null && other.name == "Ground";

        void Collided(string message, Collision2D c)
        {
            if (Ground(c.collider.gameObject)) return;
            var contact = c.contactCount > 0 ? $"{Of(c.GetContact(0).collider)} / {Of(c.GetContact(0).otherCollider)}" : "none";
            var line = $"{name}.{message}: gameObject {Of(c.gameObject.transform)}, transform {Of(c.transform)}, collider {Of(c.collider)}, otherCollider {Of(c.otherCollider)}, rigidbody {Of(c.rigidbody)}, otherRigidbody {Of(c.otherRigidbody)}, contacts {c.contactCount}, contact 0 collider / otherCollider {contact}";
            Write(message, line, Of(c.collider));
        }

        void Triggered(string message, Collider2D other)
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

        void OnCollisionEnter2D(Collision2D c) => Collided(nameof(OnCollisionEnter2D), c);
        void OnCollisionStay2D(Collision2D c) => Collided(nameof(OnCollisionStay2D), c);
        void OnCollisionExit2D(Collision2D c) => Collided(nameof(OnCollisionExit2D), c);
        void OnTriggerEnter2D(Collider2D other) => Triggered(nameof(OnTriggerEnter2D), other);
        void OnTriggerStay2D(Collider2D other) => Triggered(nameof(OnTriggerStay2D), other);
        void OnTriggerExit2D(Collider2D other) => Triggered(nameof(OnTriggerExit2D), other);
    }
}
