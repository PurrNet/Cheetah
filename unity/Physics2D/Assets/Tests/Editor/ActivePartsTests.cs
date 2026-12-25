// What the runner says as the simulation turns off an object whose 2D collider, or one under it, is in the body of a
// PurrRigidbody2D above it (PurrRunner.Active.cs, PartsOff): the simulation keeps that collider in the body while the
// object is off, where Unity takes it out. Said once for each object, with what to write;
// an object whose colliders are its own body's, a body's own object, or one under a Rigidbody2D of Unity's own, which
// is no body of the match's, is said nothing of. The 3D project has the same for a PurrRigidbody
// (Yard.EditorTests.ActivePartsTests).

using System.Collections.Generic;
using System.Text.RegularExpressions;
using NUnit.Framework;
using PurrNet.Cheetah.Unity;
using UnityEngine;
using UnityEngine.TestTools;
using PurrRigidbody2D = PurrNet.Cheetah.PurrRigidbody2D;

namespace Yard2D.EditorTests
{
    public class ActivePartsTests
    {
        readonly List<GameObject> made = new List<GameObject>();

        [TearDown]
        public void Gone()
        {
            foreach (var o in made)
                if (o != null) Object.DestroyImmediate(o);
            made.Clear();
        }

        GameObject Make(string name, GameObject parent = null)
        {
            var o = new GameObject(name);
            made.Add(o);
            if (parent != null) o.transform.SetParent(parent.transform, false);
            return o;
        }

        [Test]
        public void AnObjectTurnedOffWithACollidersInABodyAboveIsSaidOnce()
        {
            var runner = Make("Runner").AddComponent<PurrRunner>();
            // Sled's PurrRigidbody2D, with Blade's collider, Tooth's under Rack, and Wagon with a PurrRigidbody2D of its
            // own; and Debris, a Rigidbody2D of Unity's own, with Chip's collider under it
            var sled = Make("Sled");
            sled.AddComponent<PurrRigidbody2D>();
            sled.AddComponent<BoxCollider2D>();
            var blade = Make("Blade", sled);
            blade.AddComponent<BoxCollider2D>();
            var rack = Make("Rack", sled);
            Make("Tooth", rack).AddComponent<CircleCollider2D>();
            var wagon = Make("Wagon", sled);
            wagon.AddComponent<PurrRigidbody2D>();
            wagon.AddComponent<BoxCollider2D>();
            var debris = Make("Debris");
            debris.AddComponent<Rigidbody2D>();
            var chip = Make("Chip", debris);
            chip.AddComponent<BoxCollider2D>();

            LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Blade's Collider2D stays part of Sled's PurrRigidbody2D while Blade is off, so it still collides\. " +
                @"To stop that, also turn the collider off in simulated code with `GetComponent<Collider2D>\(\)\.enabled = false;`\.$"));
            runner.PartsOff(blade);
            runner.PartsOff(blade);
            LogAssert.Expect(LogType.Warning, new Regex(@"^Purr: Tooth's Collider2D stays part of Sled's PurrRigidbody2D while Rack is off, "));
            runner.PartsOff(rack);
            runner.PartsOff(wagon);
            runner.PartsOff(sled);
            runner.PartsOff(chip);
            LogAssert.NoUnexpectedReceived();
        }
    }
}
