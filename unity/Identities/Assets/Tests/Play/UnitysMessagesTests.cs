// What Unity sends a MonoBehaviour's static methods by their names: its own messages (Update, Start) and SendMessage's.
// The post-processor renames a static [On] method as it renames an instance one, and a static method is in no facts'
// methods, so one marked or unmarked in Play keeps its old name in the loaded assembly:
// Unity sending it a message by that name is the only way the old name could still be called.

using System.Collections;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.TestTools;

namespace Identities.Tests
{
    public class UnitysMessagesTests
    {
        public class Statics : MonoBehaviour
        {
            public static int updates, starts, sent;
            public int instanceUpdates;

            static void Start() => starts++;
            static void Update() => updates++;
            static void Called() => sent++;
            void LateUpdate() => instanceUpdates++;
        }

        [UnityTest]
        public IEnumerator UnitySendsAStaticMethodNoMessage()
        {
            Statics.updates = Statics.starts = Statics.sent = 0;
            var made = new GameObject("Statics").AddComponent<Statics>();
            for (var i = 0; i < 5; i++) yield return null;
            made.gameObject.SendMessage("Called", SendMessageOptions.DontRequireReceiver);
            made.BroadcastMessage("Called", SendMessageOptions.DontRequireReceiver);
            Debug.Log($"[measured] a MonoBehaviour's static methods, Unity {Application.unityVersion}: over {made.instanceUpdates} frames its instance LateUpdate ran in, " +
                      $"its static Update ran {Statics.updates} times and its static Start {Statics.starts}; SendMessage and BroadcastMessage called its static method {Statics.sent} times");
            Assert.Greater(made.instanceUpdates, 0, "the object was updated");
            Assert.AreEqual(0, Statics.updates, "Unity sends no static Update");
            Assert.AreEqual(0, Statics.starts, "...nor a static Start");
            Assert.AreEqual(0, Statics.sent, "...and SendMessage calls no static method");
            Object.Destroy(made.gameObject);
        }
    }
}
